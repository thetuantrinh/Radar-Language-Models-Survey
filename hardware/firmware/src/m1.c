/*
 * M1 contrastive radar-text matching on the micro-Doppler stream, see m1.h.
 *
 * Derived from the gesture firmware (iwrl6432aop_udoppler_gesture/src/gest.c): same window, noise gate,
 * telemetry and timing method; the 10-way classification head is replaced by a 64-dim embedding and a
 * cosine match against a label bank of offline text embeddings.
 *
 * Timing: ClockP_getTimeUsec() = wall-clock microseconds. Do NOT use CycleCounterP for budgets on this
 * device: with the M4F on FAST_CLK the DWT counter advances at 40 M/s, and SOC_getSelfCpuClk() returns a
 * fixed 160 MHz (see the gesture firmware README, "Clock note").
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/HwiP.h>
#include <kernel/dpl/SemaphoreP.h>

#include "FreeRTOS.h"
#include "task.h"

#include "udop.h"
#include "m1.h"
#include "m1_core.h"
#include "gest_core.h"
#include "model.h"
#include "model_testdata.h"
#include "ina_meas.h"
#include "diag.h"
#include "gest_cfg.h"

/* Large buffers in their own section (RAM3, see linker.cmd), zeroed by Udop_gestBufInit() */
#define M1_BUF    __attribute__((section(".gestbuf"), aligned(8)))

static Gest_Ring gM1Ring M1_BUF;                        /* last 20 frames, raw units       19.2 KB */
static float     gM1In[MODEL_IN_SIZE] M1_BUF;           /* window handed to the task       19.2 KB */
static float     gM1Work[2U * GEST_CELLS] M1_BUF;       /* gate scratch                     6.4 KB */
static int8_t    gM1InQ[MODEL_IN_SIZE] M1_BUF;          /* int8 encoder input               4.8 KB */
static M1_Bank   gM1Bank;                               /* label bank                       ~9 KB */

static M1_Cfg            gM1Cfg = { 1U, GEST_HOP_DEFAULT, M1_PRINT_ALL, GEST_GATE_DB_DEFAULT };
static M1_Stats          gM1Stats;
static volatile uint8_t  gM1Busy;                       /* gM1In / gM1Bank owned by the M1 task or a CLI command */
static volatile uint32_t gM1InFrame;
static volatile uint64_t gM1InUs;
static volatile uint64_t gM1InFrameUs;
static volatile uint8_t  gM1GeomErr;
static uint32_t          gM1LastFrame = 0xFFFFFFFFU;
static uint32_t          gM1Since;
static int32_t           gM1LastPrinted = -1;
static uint32_t          gM1InaFound;

/* Telemetry queue (UDOP lines for the visualizer), as in the gesture firmware */
#define M1_TLM_DEPTH            (8U)
#define M1_TLM_MAX_BINS         (112U)
typedef struct M1_TlmCol_t
{
    uint32_t frame;
    uint16_t bin;
    uint16_t n;
    uint8_t  db2[M1_TLM_MAX_BINS];
} M1_TlmCol;
static M1_TlmCol         gM1Tlm[M1_TLM_DEPTH];
static volatile uint32_t gM1TlmHead, gM1TlmTail, gM1TlmDropped;
static volatile uint32_t gM1TlmDecim = 0U;              /* off by default: the M1 lines are the output */
static SemaphoreP_Object gM1TlmSem;
static TaskHandle_t      gM1TlmTask;
static StaticTask_t      gM1TlmTaskObj;
static StackType_t       gM1TlmTaskStack[M1_TLM_TASK_STACK_WORDS] __attribute__((aligned(32)));

static SemaphoreP_Object gM1Sem;
static TaskHandle_t      gM1Task;
static StaticTask_t      gM1TaskObj;
static StackType_t       gM1TaskStack[M1_TASK_STACK_WORDS] __attribute__((aligned(32)));

static void M1_cfgGet(M1_Cfg *cfg)
{
    uintptr_t key = HwiP_disable();
    *cfg = gM1Cfg;
    HwiP_restore(key);
}

static void M1_updateTap(void)
{
    Udop_setCplxTap((uint8_t)((gM1Cfg.enable != 0U) || (gM1TlmDecim != 0U)));
}

/* One M1 inference on gM1In (raw window, modified in place): gate + scale, quantize, int8 encoder,
 * embedding, cosine match. Times in us (wall clock). Returns the model_run status. */
typedef struct M1_Times_t
{
    uint32_t gate, quant, net, match;
} M1_Times;

/* raw = 1: gM1In holds a raw window (gate + scale applied here); raw = 0: it already holds the model input
 * (a test vector), the gate/scale step is skipped and timed as 0 */
static int32_t M1_infer(uint32_t raw, float gateDb, M1_Result *res, float *sims, uint32_t *kept, M1_Times *t)
{
    int8_t   outQ[MODEL_OUT_SIZE];
    float    z[M1_DIM];
    float    med;
    uint64_t t0, t1, t2, t3, t4;
    int32_t  rc;

    t0    = ClockP_getTimeUsec();
    *kept = (raw != 0U) ? Gest_preprocess(gM1In, gateDb, GEST_SCALE, gM1Work, &med) : 0U;
    t1    = ClockP_getTimeUsec();
    model_quantize_input(gM1In, gM1InQ);
    t2    = ClockP_getTimeUsec();
    rc    = model_run(gM1InQ, outQ);
    t3    = ClockP_getTimeUsec();
    if (rc == 0)
    {
        (void)M1_embed(outQ, z);
        M1_match(&gM1Bank, z, sims, res);
    }
    t4 = ClockP_getTimeUsec();
    t->gate  = (uint32_t)(t1 - t0);
    t->quant = (uint32_t)(t2 - t1);
    t->net   = (uint32_t)(t3 - t2);
    t->match = (uint32_t)(t4 - t3);
    return rc;
}

/**************************************************************************
 ************************ Stream task side (per frame) ********************
 **************************************************************************/

static void M1_tlmPush(uint32_t frameIdx, const float *cplx, const Udop_Geom *g)
{
    uint32_t   decim = gM1TlmDecim, k, v, n, k0, nva = g->numTx * g->numRx;
    M1_TlmCol *c;
    Udop_Cfg   ucfg;

    if ((decim == 0U) || (cplx == NULL) || ((frameIdx % decim) != 0U))
    {
        return;
    }
    if (((gM1TlmHead + 1U) % M1_TLM_DEPTH) == gM1TlmTail)
    {
        gM1TlmDropped++;
        return;
    }
    Udop_cfgGet(&ucfg);
    n  = (g->numLoops > M1_TLM_MAX_BINS) ? M1_TLM_MAX_BINS : g->numLoops;
    k0 = (g->numLoops - n) / 2U;
    c  = &gM1Tlm[gM1TlmHead];
    c->frame = frameIdx;
    c->bin   = ucfg.rangeBin;
    c->n     = (uint16_t)n;
    for (k = 0U; k < n; k++)
    {
        const float *p = &cplx[(k0 + k) * nva * 2U];
        float        s = 0.0f, d;
        for (v = 0U; v < nva; v++)
        {
            s += (p[2U * v] * p[2U * v]) + (p[(2U * v) + 1U] * p[(2U * v) + 1U]);
        }
        d = (s > 1.0f) ? (20.0f * log10f(s)) : 0.0f;
        c->db2[k] = (uint8_t)((d > 255.0f) ? 255.0f : (d + 0.5f));
    }
    gM1TlmHead = (gM1TlmHead + 1U) % M1_TLM_DEPTH;
    SemaphoreP_post(&gM1TlmSem);
}

static void M1_tlmTask(void *args)
{
    static const char hex[] = "0123456789abcdef";
    char     line[16U + (2U * M1_TLM_MAX_BINS) + 4U];
    uint32_t k, len;

    while (1)
    {
        SemaphoreP_pend(&gM1TlmSem, SystemP_WAIT_FOREVER);
        while (gM1TlmTail != gM1TlmHead)
        {
            const M1_TlmCol *c = &gM1Tlm[gM1TlmTail];
            len = (uint32_t)snprintf(line, sizeof(line), "UDOP %u %u ", c->frame, c->bin);
            for (k = 0U; (k < c->n) && ((len + 4U) < sizeof(line)); k++)
            {
                line[len++] = hex[c->db2[k] >> 4];
                line[len++] = hex[c->db2[k] & 0xFU];
            }
            line[len++] = '\r';
            line[len++] = '\n';
            line[len]   = '\0';
            gM1TlmTail = (gM1TlmTail + 1U) % M1_TLM_DEPTH;
            CLI_write("%s", line);
        }
    }
}

void M1_onFrame(uint32_t frameIdx, const float *cplx, const Udop_Geom *g)
{
    M1_Cfg cfg;

    M1_tlmPush(frameIdx, cplx, g);
    M1_cfgGet(&cfg);
    if ((cfg.enable == 0U) || (cplx == NULL))
    {
        gM1Ring.count = 0U;
        gM1LastFrame  = 0xFFFFFFFFU;
        return;
    }
    if ((frameIdx == 0U) || (frameIdx != (gM1LastFrame + 1U)))
    {
        if ((frameIdx != 0U) && (gM1LastFrame != 0xFFFFFFFFU))
        {
            gM1Stats.gaps++;
        }
        Gest_ringReset(&gM1Ring);
        gM1Since = 0U;
    }
    gM1LastFrame = frameIdx;

    if (Gest_ringPush(&gM1Ring, cplx, g->numLoops, g->numTx, g->numRx) != 0)
    {
        gM1GeomErr = 1U;
        return;
    }
    gM1Since++;
    if ((gM1Ring.count == GEST_WIN) && (gM1Since >= cfg.hop))
    {
        gM1Since = 0U;
        if (gM1Busy != 0U)
        {
            gM1Stats.skippedBusy++;
            return;
        }
        Gest_ringWindow(&gM1Ring, gM1In);
        gM1InFrame   = frameIdx;
        gM1InFrameUs = gDiagFrameDoneUs;
        gM1InUs      = ClockP_getTimeUsec();
        gM1Busy      = 1U;
        gM1Stats.windows++;
        SemaphoreP_post(&gM1Sem);
    }
}

/**************************************************************************
 ******************************** M1 task *********************************
 **************************************************************************/

static void M1_print(const M1_Cfg *cfg, uint32_t frame, const M1_Result *r, uint32_t kept, const M1_Times *t)
{
    if ((cfg->print == M1_PRINT_OFF) || ((cfg->print == M1_PRINT_CHANGE) && (r->best == gM1LastPrinted)))
    {
        return;
    }
    gM1LastPrinted = r->best;
    if (cfg->print == M1_PRINT_ALL)
    {
        /* M1 <frame> <idx> <label> <cos> <prob> | <idx2> <label2> <cos2> | <gate> <quant> <net> <match> us <cells> */
        CLI_write("M1 %u %d %s %.3f %.3f | %d %s %.3f | %u %u %u %u us %u\r\n", frame, r->best,
                  gM1Bank.name[r->best], (double)r->cos, (double)r->prob, r->second,
                  (r->second >= 0) ? gM1Bank.name[r->second] : "-", (double)r->cos2, t->gate, t->quant, t->net,
                  t->match, kept);
    }
    else
    {
        CLI_write("M1 %u %d %s %.3f\r\n", frame, r->best, gM1Bank.name[r->best], (double)r->cos);
    }
}

static void M1_task(void *args)
{
    M1_Cfg    cfg;
    M1_Result res;
    M1_Times  t;
    float     sims[M1_BANK_MAX];
    uint64_t  ts, te;
    uint32_t  kept, frame, tot;
    int32_t   rc;

    while (1)
    {
        SemaphoreP_pend(&gM1Sem, SystemP_WAIT_FOREVER);
        M1_cfgGet(&cfg);
        frame = gM1InFrame;
        ts    = ClockP_getTimeUsec();
        Diag_latAdd(DIAG_LAT_WAIT, (uint32_t)(ts - gM1InUs));
        rc = M1_infer(1U, cfg.gateDb, &res, sims, &kept, &t);
        te = ClockP_getTimeUsec();
        gM1Busy = 0U;
        if ((rc != 0) || (res.best < 0))
        {
            gM1Stats.errors++;
            CLI_write("M1 error: model_run %d, labels %u\r\n", rc, gM1Bank.count);
            continue;
        }
        tot = (uint32_t)(te - ts);
        Diag_latAdd(DIAG_LAT_GATE, t.gate);
        Diag_latAdd(DIAG_LAT_QUANT, t.quant);
        Diag_latAdd(DIAG_LAT_NET, t.net);
        Diag_latAdd(DIAG_LAT_MATCH, t.match);
        Diag_latAdd(DIAG_LAT_PRED, tot);
        Diag_latAdd(DIAG_LAT_E2E, (uint32_t)(te - gM1InFrameUs));
        gM1Stats.inferences++;
        gM1Stats.lastFrame   = frame;
        gM1Stats.lastLabel   = res.best;
        gM1Stats.lastCos     = res.cos;
        gM1Stats.lastProb    = res.prob;
        gM1Stats.lastKept    = kept;
        gM1Stats.lastGateUs  = t.gate;
        gM1Stats.lastQuantUs = t.quant;
        gM1Stats.lastNetUs   = t.net;
        gM1Stats.lastMatchUs = t.match;
        if (tot > gM1Stats.maxTotalUs)
        {
            gM1Stats.maxTotalUs = tot;
        }
        M1_print(&cfg, frame, &res, kept, &t);
    }
}

void M1_init(void)
{
    int32_t status;

    M1_bankInit(&gM1Bank);
    Gest_ringReset(&gM1Ring);
    M1_updateTap();
    status  = SemaphoreP_constructBinary(&gM1Sem, 0);
    status |= SemaphoreP_constructCounting(&gM1TlmSem, 0U, M1_TLM_DEPTH);
    DebugP_assert(status == SystemP_SUCCESS);
    gM1Task = xTaskCreateStatic(M1_task, "m1", M1_TASK_STACK_WORDS, NULL, M1_TASK_PRI, gM1TaskStack, &gM1TaskObj);
    configASSERT(gM1Task != NULL);
    gM1TlmTask = xTaskCreateStatic(M1_tlmTask, "m1_tlm", M1_TLM_TASK_STACK_WORDS, NULL, M1_TLM_TASK_PRI,
                                   gM1TlmTaskStack, &gM1TlmTaskObj);
    configASSERT(gM1TlmTask != NULL);
    gM1InaFound = Ina_init();
}

/**************************************************************************
 ********************************** CLI ***********************************
 **************************************************************************/

void M1_printInfo(void)
{
    CLI_write("M1 radar-text matcher: encoder %s (int8, input %s, %lu MACs, %u-dim embedding), %u labels, "
              "logit scale %.2f, INA228 rails found %u of %u\r\n", MODEL_NAME, MODEL_INPUT_SHAPE,
              (unsigned long)MODEL_MACS, M1_DIM, gM1Bank.count, (double)M1_LOGIT_SCALE, gM1InaFound, INA_NUM_RAILS);
}

/* Take the classifier buffers for a CLI command; 0 on success */
static int32_t M1_acquire(void)
{
    uintptr_t key = HwiP_disable();
    int32_t   rc  = (gM1Busy != 0U) ? -1 : 0;

    if (rc == 0)
    {
        gM1Busy = 1U;
    }
    HwiP_restore(key);
    if (rc != 0)
    {
        CLI_write("Error: matcher busy, try again (or m1Cfg 0 ...)\r\n");
    }
    return rc;
}

/* Newest raw window of the ring (returns 1), or, if the radar has not filled it yet, the first test vector,
 * which is already a model input (returns 0) */
static uint32_t M1_loadWindow(void)
{
    if (gM1Ring.count == GEST_WIN)
    {
        Gest_ringWindow(&gM1Ring, gM1In);
        return 1U;
    }
    memcpy(gM1In, model_test_inputs, sizeof(gM1In));
    return 0U;
}

/* m1Cfg <enable 0/1> <hop 1..20> <noiseGate dB, -1 = off> <print 0..3> */
int32_t M1_cliCfg(int32_t argc, char *argv[])
{
    M1_Cfg    cfg;
    long      en, hop, pr;
    float     gate;
    uintptr_t key;

    if (argc != 5)
    {
        return -1;
    }
    en   = strtol(argv[1], NULL, 0);
    hop  = strtol(argv[2], NULL, 0);
    gate = (float)atof(argv[3]);
    pr   = strtol(argv[4], NULL, 0);
    if ((en < 0) || (en > 1) || (hop < 1) || (hop > (long)GEST_WIN) || (gate > 40.0f) || (pr < 0) || (pr > 3))
    {
        CLI_write("Error: m1Cfg <enable 0/1> <hop 1..%u frames> <noiseGate 0..40 dB, -1 = off> <print 0..3>\r\n", GEST_WIN);
        return -1;
    }
    cfg.enable = (uint8_t)en;
    cfg.hop    = (uint8_t)hop;
    cfg.gateDb = (gate < 0.0f) ? -1.0f : gate;
    cfg.print  = (uint8_t)pr;
    key = HwiP_disable();
    gM1Cfg = cfg;
    HwiP_restore(key);
    M1_updateTap();
    gM1LastPrinted = -1;
    return 0;
}

/* m1Bench [runs 1..200]: the full per-window path on the newest window, scheduler suspended
 * (interrupts still served). One BENCH line per run plus a summary, for host/m1_measure.py. */
int32_t M1_cliBench(int32_t argc, char *argv[])
{
    uint32_t  runs = (argc > 1) ? (uint32_t)atoi(argv[1]) : 10U;
    uint32_t  i, kept = 0U;
    uint64_t  sumNet = 0U, sumTot = 0U;
    uint32_t  minNet = 0xFFFFFFFFU, maxNet = 0U;
    M1_Result res;
    M1_Times  t;
    float     sims[M1_BANK_MAX];
    int32_t   rc = 0;

    if ((runs == 0U) || (runs > 200U) || (M1_acquire() != 0))
    {
        return -1;
    }
    for (i = 0U; i < runs; i++)
    {
        uint32_t raw = M1_loadWindow();
        vTaskSuspendAll();
        rc = M1_infer(raw, gM1Cfg.gateDb, &res, sims, &kept, &t);
        (void)xTaskResumeAll();
        if (rc != 0)
        {
            break;
        }
        CLI_write("BENCH %u gate %u quant %u net %u match %u total %u us | %s %.3f | sensor %u raw %u\r\n", i, t.gate,
                  t.quant, t.net, t.match, t.gate + t.quant + t.net + t.match, gM1Bank.name[res.best],
                  (double)res.cos, gUdop.sensorStarted, raw);
        sumNet += t.net;
        sumTot += t.gate + t.quant + t.net + t.match;
        minNet = (t.net < minNet) ? t.net : minNet;
        maxNet = (t.net > maxNet) ? t.net : maxNet;
    }
    gM1Busy = 0U;
    if (rc != 0)
    {
        CLI_write("Error: model_run %d\r\n", rc);
        return -1;
    }
    CLI_write("BENCHSUM runs %u net mean %u min %u max %u total mean %u us, labels %u, %lu MACs\r\n", runs,
              (uint32_t)(sumNet / runs), minNet, maxNet, (uint32_t)(sumTot / runs), gM1Bank.count,
              (unsigned long)MODEL_MACS);
    return 0;
}

/* m1SelfTest: the generated test vectors through quantize + int8 encoder; outputs must equal the PC
 * simulator's bit for bit (model_testdata.h) */
int32_t M1_cliSelfTest(int32_t argc, char *argv[])
{
    const uint32_t nTests = (uint32_t)(sizeof(model_test_outputs) / MODEL_OUT_SIZE);
    int8_t         outQ[MODEL_OUT_SIZE];
    uint32_t       i, k, bad, totalBad = 0U;
    int32_t        rc;

    if (M1_acquire() != 0)
    {
        return -1;
    }
    for (i = 0U; i < nTests; i++)
    {
        model_quantize_input(&model_test_inputs[i * MODEL_IN_SIZE], gM1InQ);
        rc  = model_run(gM1InQ, outQ);
        bad = 0U;
        for (k = 0U; k < MODEL_OUT_SIZE; k++)
        {
            bad += (outQ[k] != model_test_outputs[(i * MODEL_OUT_SIZE) + k]) ? 1U : 0U;
        }
        totalBad += bad + ((rc != 0) ? 1U : 0U);
        CLI_write("SELFTEST %u rc %d mismatching outputs %u of %u\r\n", i, rc, bad, MODEL_OUT_SIZE);
    }
    gM1Busy = 0U;
    CLI_write("SELFTEST %s (%u vectors, int8 encoder vs PC simulator)\r\n", (totalBad == 0U) ? "PASS" : "FAIL", nTests);
    return (totalBad == 0U) ? 0 : -1;
}

/* m1Label <idx> <name> <scale> <hex: 2 x 64 characters, int8 row>: set a label from an embedding that
 * host/m1_label.py computed offline with the text encoder + projection. No retraining, no text encoder
 * on the device. */
int32_t M1_cliLabel(int32_t argc, char *argv[])
{
    int8_t q[M1_DIM];
    long   idx;
    float  scale;

    if (argc != 5)
    {
        return -1;
    }
    idx   = strtol(argv[1], NULL, 0);
    scale = (float)atof(argv[3]);
    if ((idx < 0) || (idx >= (long)M1_BANK_MAX) || (M1_parseHexRow(argv[4], q) != 0))
    {
        CLI_write("Error: m1Label <idx 0..%u> <name> <scale> <%u hex characters>\r\n", M1_BANK_MAX - 1U, 2U * M1_DIM);
        return -1;
    }
    if (M1_acquire() != 0)
    {
        return -1;
    }
    if (M1_bankSet(&gM1Bank, (uint32_t)idx, argv[2], scale, q) != 0)
    {
        gM1Busy = 0U;
        CLI_write("Error: bad label row\r\n");
        return -1;
    }
    gM1Busy = 0U;
    CLI_write("LABEL %ld %s set, %u labels in the bank (%u bytes)\r\n", idx, gM1Bank.name[idx], gM1Bank.count,
              (uint32_t)(gM1Bank.count * M1_DIM * sizeof(float)));
    return 0;
}

/* m1LabelDel <idx> */
int32_t M1_cliLabelDel(int32_t argc, char *argv[])
{
    int32_t rc;

    if ((argc != 2) || (M1_acquire() != 0))
    {
        return -1;
    }
    rc = M1_bankDel(&gM1Bank, (uint32_t)strtoul(argv[1], NULL, 0));
    gM1Busy = 0U;
    return rc;
}

/* m1Bank: list the labels in use */
int32_t M1_cliBank(int32_t argc, char *argv[])
{
    uint32_t k;

    for (k = 0U; k < M1_BANK_MAX; k++)
    {
        if (gM1Bank.used[k] != 0U)
        {
            CLI_write("BANK %2u %s%s\r\n", k, gM1Bank.name[k], (k < M1_BANK_BUILTIN) ? "" : " (added)");
        }
    }
    CLI_write("BANK %u labels, %u-dim, %u bytes of RAM in use (capacity %u)\r\n", gM1Bank.count, M1_DIM,
              (uint32_t)(gM1Bank.count * M1_DIM * sizeof(float)), M1_BANK_MAX);
    return 0;
}

/* m1Energy <ms 100..60000> <mode>: integrate charge and energy on the INA228 rails over a run of fixed
 * length (accumulators cleared at the start, read at the end; no I2C traffic during the run).
 *   mode 0  as is: the CLI task sleeps, everything else (radar, matcher per m1Cfg) keeps running
 *   mode 1  busy:  scheduler suspended, the M4F spins on the clock (active-CPU baseline)
 *   mode 2  infer: scheduler suspended, back-to-back full M1 inferences (gate..match) on one window
 *   mode 3  net:   scheduler suspended, back-to-back int8 encoder only
 * For the compute energy, stop the radar first (sensorStop 0): modes 1-3 then differ only in the code
 * that runs. host/m1_measure.py runs the sequence and computes energy per inference. */
int32_t M1_cliEnergy(int32_t argc, char *argv[])
{
    uint32_t  ms, mode, n = 0U, kept, i;
    uint64_t  t0, t1, tEnd;
    Ina_Acc   acc;
    M1_Result res;
    M1_Times  tm;
    float     sims[M1_BANK_MAX];
    int8_t    outQ[MODEL_OUT_SIZE];
    double    eSum = 0.0, eRegSum = 0.0;

    if (argc != 3)
    {
        return -1;
    }
    ms   = (uint32_t)strtoul(argv[1], NULL, 0);
    mode = (uint32_t)strtoul(argv[2], NULL, 0);
    if ((ms < 100U) || (ms > 60000U) || (mode > 3U))
    {
        CLI_write("Error: m1Energy <ms 100..60000> <mode 0=as is 1=busy 2=infer 3=net>\r\n");
        return -1;
    }
    if (gUdop.spiOut != 0U)
    {
        CLI_write("Error: udopSpi 1 uses the I2C pads (PAD_AG/AH); run udopSpi 0 first\r\n");
        return -1;
    }
    if (gM1InaFound == 0U)
    {
        /* no on-board monitor: still run the load for an external meter (bench supply, USB power meter,
         * Joulescope) that integrates the board input over the same interval; ENERGYRAIL lines are omitted */
        CLI_write("Warning: no INA228 found on I2C0 - running the load for an external meter only\r\n");
    }
    if ((mode >= 1U) && (gUdop.sensorStarted != 0U))
    {
        CLI_write("Warning: radar running; for compute energy run sensorStop 0 first\r\n");
    }
    if ((mode >= 2U) && (M1_acquire() != 0))
    {
        return -1;
    }
    if (mode == 3U)
    {
        float med;
        if (M1_loadWindow() != 0U)
        {
            (void)Gest_preprocess(gM1In, gM1Cfg.gateDb, GEST_SCALE, gM1Work, &med);
        }
        model_quantize_input(gM1In, gM1InQ);
    }
    if (gM1InaFound != 0U)
    {
        (void)Ina_resetAcc();
    }
    CLI_write("ENERGYSTART mode %u ms %u\r\n", mode, ms);          /* external meter: start of the interval */
    t0   = ClockP_getTimeUsec();
    tEnd = t0 + ((uint64_t)ms * 1000U);
    if (mode == 0U)
    {
        vTaskDelay(pdMS_TO_TICKS(ms));
    }
    else
    {
        vTaskSuspendAll();
        while (ClockP_getTimeUsec() < tEnd)
        {
            if (mode == 2U)
            {
                /* the full per-window path: window copy, gate + scale, quantize, encoder, match */
                uint32_t raw = M1_loadWindow();
                (void)M1_infer(raw, gM1Cfg.gateDb, &res, sims, &kept, &tm);
            }
            else if (mode == 3U)
            {
                (void)model_run(gM1InQ, outQ);
            }
            n++;
        }
        (void)xTaskResumeAll();
    }
    t1 = ClockP_getTimeUsec();
    memset(&acc, 0, sizeof(acc));
    if (gM1InaFound != 0U)
    {
        (void)Ina_readAcc(&acc);
    }
    if (mode >= 2U)
    {
        gM1Busy = 0U;
    }
    if (mode == 1U)
    {
        n = 0U;                                                 /* spin iterations are not inferences */
    }
    CLI_write("ENERGY mode %u T_us %u N %u sensor %u\r\n", mode, (uint32_t)(t1 - t0), n, gUdop.sensorStarted);
    for (i = 0U; i < INA_NUM_RAILS; i++)
    {
        if (gInaRails[i].present != 0U)
        {
            double e = acc.charge[i] * (double)gInaRails[i].vNom;
            eSum    += e;
            eRegSum += acc.energy[i];
            CLI_write("ENERGYRAIL %s addr 0x%02x Q_uC %.3f I_mA %.4f E_QV_mJ %.4f E_reg_mJ %.4f VBUS_V %.4f\r\n",
                      gInaRails[i].name, gInaRails[i].addr, acc.charge[i] * 1e6,
                      acc.charge[i] * 1e3 / ((double)(t1 - t0) * 1e-6), e * 1e3, acc.energy[i] * 1e3,
                      (double)acc.vbus[i]);
        }
    }
    CLI_write("ENERGYSUM E_QV_mJ %.4f E_reg_mJ %.4f P_QV_mW %.3f\r\n", eSum * 1e3, eRegSum * 1e3,
              eSum * 1e3 / ((double)(t1 - t0) * 1e-6));
    return 0;
}

/* inaStatus [init]: what each INA228 reports now */
int32_t M1_cliIna(int32_t argc, char *argv[])
{
    uint32_t i;
    float    a, v;

    static const char * const sts[] = { "SUCCESS", "ERR", "ERR_TIMEOUT", "ERR_BUS_BUSY (a line held low)", "ERR_NO_ACK",
                                        "ERR_ARBITRATION_LOST", "ERR_ACCESS_ERROR", "ERR_COMMAND_FAILURE",
                                        "ERR_INVALID_COMMAND", "RESTART" };
    int32_t s;

    if ((argc > 1) && (strcmp(argv[1], "init") == 0))
    {
        if (argc > 2)
        {
            /* inaStatus init slow | fast: reopen I2C0 at 100 / 400 kHz first */
            CLI_write("I2C0 reopen at %s: %s\r\n", (strcmp(argv[2], "slow") == 0) ? "100 kHz" : "400 kHz",
                      (Ina_reopen((uint32_t)(strcmp(argv[2], "slow") == 0)) == 0) ? "ok" : "FAILED");
        }
        gM1InaFound = Ina_init();
    }
    s = gInaLastI2cStatus;
    CLI_write("INAI2C last failed transfer status %d (%s)\r\n", s, ((s <= 0) && (s >= -9)) ? sts[-s] : "?");
    for (i = 0U; i < INA_NUM_RAILS; i++)
    {
        const Ina_Rail *r = &gInaRails[i];
        if ((r->present != 0U) && (Ina_readNow(i, &a, &v) == 0))
        {
            CLI_write("INA %s addr 0x%02x shunt %.0f mOhm: I %.3f mA VBUS %.4f V (nominal %.2f V) P_nom %.3f mW\r\n",
                      r->name, r->addr, (double)r->shuntMohm, (double)(a * 1e3f), (double)v, (double)r->vNom,
                      (double)(a * r->vNom * 1e3f));
        }
        else
        {
            CLI_write("INA %s addr 0x%02x not found (err %d, id 0x%08x)\r\n", r->name, r->addr, r->err, r->idRaw);
        }
    }
    CLI_write("INASCAN %u devices on I2C0 0x40..0x4F:", gInaScanCount);
    for (i = 0U; i < gInaScanCount; i++)
    {
        CLI_write(" 0x%02x(id 0x%08x)", gInaScanAddr[i], gInaScanId[i]);
    }
    CLI_write("%s\r\n", (gInaScanCount == 0U) ? " none - is EVM switch S1.6 OFF (I2C)?" : "");
    return 0;
}

/* udopUart <N>: micro-Doppler column on the UART every N frames, 0 = off */
int32_t M1_cliUart(int32_t argc, char *argv[])
{
    long n;

    if (argc != 2)
    {
        return -1;
    }
    n = strtol(argv[1], NULL, 0);
    if ((n < 0) || (n > 1000))
    {
        return -1;
    }
    gM1TlmDecim = (uint32_t)n;
    M1_updateTap();
    return 0;
}

/* udopSpi <0|1> */
int32_t M1_cliSpi(int32_t argc, char *argv[])
{
    if (argc != 2)
    {
        return -1;
    }
    gUdop.spiOut = (uint8_t)(atoi(argv[1]) != 0);
    return 0;
}

int32_t M1_cliStatus(int32_t argc, char *argv[])
{
    M1_Cfg   cfg;
    Udop_Cfg ucfg;

    M1_cfgGet(&cfg);
    Udop_cfgGet(&ucfg);
    M1_printInfo();
    CLI_write("Config      : %s, window %u frames, hop %u, noise gate %.1f dB, print %u, range bin %u\r\n",
              (cfg.enable != 0U) ? "on" : "off", GEST_WIN, cfg.hop, (double)cfg.gateDb, cfg.print, ucfg.rangeBin);
    if (gM1GeomErr != 0U)
    {
        CLI_write("Error       : profile cannot feed the encoder\r\n");
    }
    CLI_write("Counters    : windows %u, inferences %u, skipped (busy) %u, gaps %u, errors %u\r\n",
              gM1Stats.windows, gM1Stats.inferences, gM1Stats.skippedBusy, gM1Stats.gaps, gM1Stats.errors);
    CLI_write("Memory      : arena %u B, scratch %u B, window buffers %u B, bank %u B\r\n", MODEL_ARENA_SIZE,
              MODEL_SCRATCH_SIZE, (uint32_t)(sizeof(gM1Ring) + sizeof(gM1In) + sizeof(gM1Work) + sizeof(gM1InQ)),
              (uint32_t)sizeof(gM1Bank));
    if (gM1Stats.inferences != 0U)
    {
        CLI_write("Last        : frame %u -> %s cos %.3f p %.3f, gate %u quant %u net %u match %u us (max total %u)\r\n",
                  gM1Stats.lastFrame, gM1Bank.name[gM1Stats.lastLabel], (double)gM1Stats.lastCos,
                  (double)gM1Stats.lastProb, gM1Stats.lastGateUs, gM1Stats.lastQuantUs, gM1Stats.lastNetUs,
                  gM1Stats.lastMatchUs, gM1Stats.maxTotalUs);
    }
    return 0;
}
