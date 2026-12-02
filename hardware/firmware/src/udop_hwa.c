/*
 * Copyright (C) 2022-2025 Texas Instruments Incorporated
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *   Redistributions of source code must retain the above copyright
 *   notice, this list of conditions and the following disclaimer.
 *
 *   Redistributions in binary form must reproduce the above copyright
 *   notice, this list of conditions and the following disclaimer in the
 *   documentation and/or other materials provided with the
 *   distribution.
 *
 *   Neither the name of Texas Instruments Incorporated nor the names of
 *   its contributors may be used to endorse or promote products derived
 *   from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Micro-Doppler on the HWA 1.2 (80 MHz), one RX antenna at a time, in the frame idle time:
 *
 *  1. EDMA   frame buffer [chirp][rx][sample] --(gather RX r)--> M0 [chirp][sample]  int16
 *  2. HWA    paramset 0: range FFT, real input, Hann window, keep N/2 bins, written transposed
 *            M0 --> M1 [range bin][chirp]  complex int16
 *  3. M4F    (only if clutter removal or BPM)  M1 --EDMA--> RAM: BPM decode (TX0 = (e+o)/2,
 *            TX1 = (e-o)/2) and/or subtract the mean over the loops per range bin and TX,
 *            RAM --EDMA--> M1
 *  4. HWA    paramsets 1..numTx: Doppler FFT over the loops of one TX (every numTx-th chirp),
 *            Hann window, magnitude  M1 --> M2 [tx][range bin][doppler]  uint32
 *  5. M4F    M2 --EDMA--> RAM, |.|^2 of the selected virtual antennas added into the
 *            range-Doppler power map (fftshifted, in the SPI packet)
 *
 * After the last RX: optional peak tracking picks the range bin, and the micro-Doppler column is
 * the sum of the map rows rangeBin +/- halfWidth.
 *
 * Fixed-point budget (no butterfly scaling needed):
 *   range FFT  |x| <= 2047 (12-bit ADC), Hann coherent gain sum(w) = (N-1)/2 < 32 -> |X| < 32767
 *              fits the complex int16 output without shifting (dstScale 0).
 *   Doppler    |X| < 2^15 x 2^5 = 2^20 < 2^23 (24-bit internal); magnitude written as uint32 with
 *              dstScale 8 = the plain 24-bit value.
 */

#include <stdint.h>
#include <string.h>
#include <math.h>

#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/HwiP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/SemaphoreP.h>
#include <drivers/edma.h>
#include <drivers/hwa.h>
#include <drivers/soc.h>
#include <drivers/hw_include/cslr_soc.h>

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"

#include "udop.h"
#include "diag.h"

/* HWA local memory banks as seen by the CPU and the EDMA */
#define UDOP_HWA_M0             (CSL_APP_HWA_DMA0_RAM_BANK0_BASE)   /* ADC samples of one RX   */
#define UDOP_HWA_M1             (CSL_APP_HWA_DMA0_RAM_BANK1_BASE)   /* range FFT (transposed)  */
#define UDOP_HWA_M2             (CSL_APP_HWA_DMA0_RAM_BANK2_BASE)   /* Doppler magnitude       */
#define UDOP_HWA_M3             (CSL_APP_HWA_DMA0_RAM_BANK3_BASE)   /* complex Doppler, 1 bin  */

#define UDOP_PSET_RANGE         (0U)
#define UDOP_PSET_DOPPLER       (1U)    /* magnitude TX0..numTx-1, then complex (1 bin) TX0..numTx-1 */

#define UDOP_HWA_TIMEOUT_MS     (20U)
#define UDOP_DMA_TIMEOUT_US     (5000U)
#define UDOP_EDMA_QUEUE         (0U)

/* Zero-velocity guard used by the peak tracker: Doppler bins N/2 +/- this are ignored */
#define UDOP_TRACK_ZERO_GUARD   (1U)

/**************************************************************************
 ****************************** Buffers ***********************************
 **************************************************************************/

/* Range FFT of one RX (BPM decode / clutter removal are done here) and Doppler magnitude of one RX */
static int16_t  gUdopWork[UDOP_HWA_BANK_BYTES / sizeof(int16_t)] __attribute__((aligned(32)));
static uint32_t gUdopMag[UDOP_HWA_BANK_BYTES / sizeof(uint32_t)] __attribute__((aligned(32)));
/* Range-Doppler power map of the frame (copied into the packet with outputMode bit 0) */
static float    gUdopRd[UDOP_MAX_RANGE_X_DOPPLER] __attribute__((aligned(32)));
/* Micro-Doppler column when it is not part of the packet (outputMode 4) */
static float    gUdopCol[UDOP_MAX_DOPPLER_BINS] __attribute__((aligned(8)));
/* Complex Doppler spectrum of the selected bin, one RX: [tx][doppler][imag, real] int32 (HWA order) */
static int32_t  gUdopCplx[2U * UDOP_MAX_DOPPLER_BINS * 2U] __attribute__((aligned(32)));
static uint32_t gUdopWin[UDOP_MAX_DOPPLER_BINS] __attribute__((aligned(8)));
/* Complex block of the selected bin when it is not part of the packet (gesture classifier input),
 * [doppler (fftshifted)][tx][rx][re, im] float, same layout as in the packet */
static float    gUdopCplxTap[UDOP_MAX_DOPPLER_BINS * 2U * 3U * 2U] __attribute__((section(".gestbuf"), aligned(8)));
static volatile uint8_t gUdopCplxTapOn;
static const float     *gUdopCplxLast;

/**************************************************************************
 **************************** Local state *********************************
 **************************************************************************/

static HWA_Handle        gHwaHandle = NULL;
static SemaphoreP_Object gHwaDoneSem;

static uint32_t gDmaBase;
static uint32_t gDmaRegion;
static uint32_t gDmaCh    = EDMA_RESOURCE_ALLOC_ANY;
static uint32_t gDmaTcc   = EDMA_RESOURCE_ALLOC_ANY;
static uint32_t gDmaParam = EDMA_RESOURCE_ALLOC_ANY;

static uint32_t Udop_log2(uint32_t x)
{
    uint32_t n = 0U;

    while ((1UL << n) < x)
    {
        n++;
    }
    return n;
}

static uint8_t Udop_isPow2(uint32_t x)
{
    return (uint8_t)((x != 0U) && ((x & (x - 1U)) == 0U));
}

static inline int16_t Udop_sat16(int32_t v)
{
    if (v > 32767)
    {
        v = 32767;
    }
    if (v < -32768)
    {
        v = -32768;
    }
    return (int16_t)v;
}

/**************************************************************************
 ************************* Live configuration *****************************
 **************************************************************************/

void Udop_cfgDefaults(Udop_Cfg *cfg)
{
    memset((void *)cfg, 0, sizeof(*cfg));
    cfg->rangeBin       = 11U;      /* replaced by 0.5 m at sensorStart unless set by the user */
    cfg->halfWidth      = 1U;
    cfg->vaMask         = 0x3FU;    /* all 6 virtual antennas */
    cfg->trackMinM      = 0.2f;     /* AOP TX->RX leakage and HPF region excluded from tracking */
    cfg->clutterRemoval = 1U;
    cfg->trackEnable    = 0U;
    cfg->outputMode     = 0U;
    cfg->rangeBinSet    = 0U;
}

/* The CLI task (low priority) writes, the stream task (high priority) reads once per frame */
void Udop_cfgGet(Udop_Cfg *cfg)
{
    uintptr_t key = HwiP_disable();
    *cfg = gUdop.cfg;
    HwiP_restore(key);
}

void Udop_cfgSet(const Udop_Cfg *cfg)
{
    uintptr_t key = HwiP_disable();
    gUdop.cfg = *cfg;
    HwiP_restore(key);
}

void Udop_setCplxTap(uint8_t on)
{
    gUdopCplxTapOn = on;
}

/* Valid until the packet is sent (the SPI RX DMA writes back into the packet buffer) */
const float *Udop_cplxLast(void)
{
    return gUdopCplxLast;
}

uint32_t Udop_pktBytes(uint32_t outputMode)
{
    uint32_t n = UDOP_PKT_HEADER_BYTES;

    if (UDOP_OUT_HAS_COLUMN(outputMode))
    {
        n += 4U * gUdop.geom.numLoops;
    }
    if (UDOP_OUT_HAS_MAP(outputMode))
    {
        n += 4U * gUdop.geom.numRangeBins * gUdop.geom.numLoops;
    }
    if (UDOP_OUT_HAS_CPLX(outputMode))
    {
        n += UDOP_PKT_CPLX_HDR_BYTES + (8U * gUdop.geom.numLoops * gUdop.geom.numVa);
    }
    return n;
}

/**************************************************************************
 ******************************** EDMA ************************************
 **************************************************************************/

/* HWA memory is addressed as is by the EDMA, M4F RAM through its system (EDMA) alias */
static uint32_t Udop_dmaAddr(uint32_t cpuAddr)
{
    if ((cpuAddr >= CSL_APP_HWA_DMA0_U_BASE) && (cpuAddr < (CSL_APP_HWA_DMA0_U_BASE + SOC_HWA_MEM_SIZE)))
    {
        return cpuAddr;
    }
    return (uint32_t)SOC_virtToPhy((void *)cpuAddr);
}

/* Blocking 2D copy (AB-synchronized, one manual trigger) between M4F RAM and HWA memory */
static int32_t Udop_dmaCopy(uint32_t dst, uint32_t src, uint16_t aCnt, uint16_t bCnt, int16_t srcBIdx, int16_t dstBIdx)
{
    EDMACCPaRAMEntry p;
    uint64_t         t0;

    EDMACCPaRAMEntry_init(&p);
    p.srcAddr    = Udop_dmaAddr(src);
    p.destAddr   = Udop_dmaAddr(dst);
    p.aCnt       = aCnt;
    p.bCnt       = bCnt;
    p.cCnt       = 1U;
    p.bCntReload = 0U;
    p.srcBIdx    = srcBIdx;
    p.destBIdx   = dstBIdx;
    p.srcCIdx    = 0;
    p.destCIdx   = 0;
    p.linkAddr   = 0xFFFFU;
    p.opt        = EDMA_OPT_TCINTEN_MASK | EDMA_OPT_SYNCDIM_MASK |
                   ((gDmaTcc << EDMA_OPT_TCC_SHIFT) & EDMA_OPT_TCC_MASK);

    EDMAClrIntrRegion(gDmaBase, gDmaRegion, gDmaTcc);
    EDMASetPaRAM(gDmaBase, gDmaParam, &p);
    EDMAEnableTransferRegion(gDmaBase, gDmaRegion, gDmaCh, EDMA_TRIG_MODE_MANUAL);

    t0 = ClockP_getTimeUsec();
    while (EDMAReadIntrStatusRegion(gDmaBase, gDmaRegion, gDmaTcc) == 0U)
    {
        if ((ClockP_getTimeUsec() - t0) > UDOP_DMA_TIMEOUT_US)
        {
            gUdop.stats.dmaErrCnt++;
            return SystemP_FAILURE;
        }
    }
    EDMAClrIntrRegion(gDmaBase, gDmaRegion, gDmaTcc);
    return SystemP_SUCCESS;
}

/**************************************************************************
 ******************************** HWA *************************************
 **************************************************************************/

static void Udop_hwaDoneCb(void *arg)
{
    SemaphoreP_post(&gHwaDoneSem);
}

/* Run paramsets startIdx..stopIdx once (the first one waits for the software trigger) */
static int32_t Udop_hwaRun(uint8_t startIdx, uint8_t stopIdx, uint32_t *hwaUs)
{
    HWA_CommonConfig cc;
    int32_t          status;
    uint64_t         t0;

    memset((void *)&cc, 0, sizeof(cc));
    cc.configMask    = HWA_COMMONCONFIG_MASK_PARAMSTARTIDX | HWA_COMMONCONFIG_MASK_PARAMSTOPIDX |
                       HWA_COMMONCONFIG_MASK_NUMLOOPS;
    cc.paramStartIdx = startIdx;
    cc.paramStopIdx  = stopIdx;
    cc.numLoops      = 1U;
    status = HWA_configCommon(gHwaHandle, &cc);
    if (status != SystemP_SUCCESS)
    {
        gUdop.stats.hwaErrCnt++;
        return status;
    }

    (void)SemaphoreP_pend(&gHwaDoneSem, SystemP_NO_WAIT);
    t0 = ClockP_getTimeUsec();
    status  = HWA_enable(gHwaHandle, 1U);
    status |= HWA_setSoftwareTrigger(gHwaHandle);
    if ((status == SystemP_SUCCESS) && (SemaphoreP_pend(&gHwaDoneSem, UDOP_HWA_TIMEOUT_MS) != SystemP_SUCCESS))
    {
        status = SystemP_FAILURE;
    }
    *hwaUs += (uint32_t)(ClockP_getTimeUsec() - t0);
    (void)HWA_enable(gHwaHandle, 0U);
    if (status != SystemP_SUCCESS)
    {
        gUdop.stats.hwaErrCnt++;
    }
    return status;
}

/* time since *ts, and *ts = now (consecutive stages of the latency statistics) */
static inline uint32_t Udop_lapUs(uint64_t *ts)
{
    uint64_t now = ClockP_getTimeUsec();
    uint32_t us  = (uint32_t)(now - *ts);

    *ts = now;
    return us;
}

/* Symmetric Hann (numpy np.hanning), Q17, as mathUtils_genWindow() of the SDK */
static int32_t Udop_loadHann(uint32_t n, uint32_t offsetWords)
{
    uint32_t i;
    uint32_t one = 1UL << UDOP_WIN_QFORMAT;
    float    phi = (2.0f * 3.14159265358979f) / (float)(n - 1U);

    for (i = 0U; i < n; i++)
    {
        uint32_t v = (uint32_t)(((float)one * 0.5f * (1.0f - cosf(phi * (float)i))) + 0.5f);
        gUdopWin[i] = (v >= one) ? (one - 1U) : v;
    }
    return HWA_configRam(gHwaHandle, HWA_RAM_TYPE_WINDOW_RAM, (uint8_t *)gUdopWin, n * sizeof(uint32_t),
                         offsetWords * sizeof(uint32_t));
}

static int32_t Udop_hwaParamSets(const Udop_Geom *g)
{
    HWA_ParamConfig p;
    int32_t         status;
    uint32_t        tx;
    uint32_t        m2TxBytes = g->numRangeBins * g->numLoops * sizeof(uint32_t);

    /* Paramset 0: range FFT. src M0 [chirp][sample] real int16, dst M1 [range][chirp] complex int16 */
    memset((void *)&p, 0, sizeof(p));
    p.triggerMode                         = HWA_TRIG_MODE_SOFTWARE;
    p.accelMode                           = HWA_ACCELMODE_FFT;
    p.source.srcAddr                      = (uint16_t)HWADRV_ADDR_TRANSLATE_CPU_TO_HWA(UDOP_HWA_M0);
    p.source.srcAcnt                      = (uint16_t)(g->numSamples - 1U);
    p.source.srcAIdx                      = (int16_t)sizeof(int16_t);
    p.source.srcBcnt                      = (uint16_t)(g->numChirps - 1U);
    p.source.srcBIdx                      = (int16_t)(g->numSamples * sizeof(int16_t));
    p.source.srcRealComplex               = HWA_SAMPLES_FORMAT_REAL;
    p.source.srcWidth                     = HWA_SAMPLES_WIDTH_16BIT;
    p.source.srcSign                      = HWA_SAMPLES_SIGNED;
    p.source.srcScale                     = 8U;     /* 16-bit sample taken as is into the 24-bit path */
    p.accelModeArgs.fftMode.fftEn         = HWA_FEATURE_BIT_ENABLE;
    p.accelModeArgs.fftMode.fftSize       = (uint8_t)Udop_log2(g->numSamples);
    p.accelModeArgs.fftMode.butterflyScaling = 0U;
    p.accelModeArgs.fftMode.windowEn      = HWA_FEATURE_BIT_ENABLE;
    p.accelModeArgs.fftMode.windowStart   = UDOP_WIN_RANGE_OFFSET;
    p.accelModeArgs.fftMode.winSymm       = HWA_FFT_WINDOW_NONSYMMETRIC;
    p.accelModeArgs.fftMode.magLogEn      = HWA_FFT_MODE_MAGNITUDE_LOG2_DISABLED;
    p.accelModeArgs.fftMode.fftOutMode    = HWA_FFT_MODE_OUTPUT_DEFAULT;
    p.complexMultiply.mode                = HWA_COMPLEX_MULTIPLY_MODE_DISABLE;
    p.dest.dstAddr                        = (uint16_t)HWADRV_ADDR_TRANSLATE_CPU_TO_HWA(UDOP_HWA_M1);
    p.dest.dstAcnt                        = (uint16_t)(g->numRangeBins - 1U);         /* positive bins only */
    p.dest.dstAIdx                        = (int16_t)(g->numChirps * 2U * sizeof(int16_t)); /* next range bin = next row */
    p.dest.dstBIdx                        = (int16_t)(2U * sizeof(int16_t));          /* next chirp = next column */
    p.dest.dstRealComplex                 = HWA_SAMPLES_FORMAT_COMPLEX;
    p.dest.dstWidth                       = HWA_SAMPLES_WIDTH_16BIT;
    p.dest.dstSign                        = HWA_SAMPLES_SIGNED;
    p.dest.dstScale                       = 0U;
    status = HWA_configParamSet(gHwaHandle, UDOP_PSET_RANGE, &p, NULL);
    status |= HWA_disableParamSetInterrupt(gHwaHandle, UDOP_PSET_RANGE,
                                           HWA_PARAMDONE_INTERRUPT_TYPE_DMA | HWA_PARAMDONE_INTERRUPT_TYPE_CPU);

    /* Paramsets 1..numTx: Doppler FFT of TX tx = every numTx-th chirp of each M1 row,
     * magnitude to M2 [tx][range][doppler] uint32 */
    for (tx = 0U; (tx < g->numTx) && (status == SystemP_SUCCESS); tx++)
    {
        memset((void *)&p, 0, sizeof(p));
        p.triggerMode                         = (tx == 0U) ? HWA_TRIG_MODE_SOFTWARE : HWA_TRIG_MODE_IMMEDIATE;
        p.accelMode                           = HWA_ACCELMODE_FFT;
        p.source.srcAddr                      = (uint16_t)HWADRV_ADDR_TRANSLATE_CPU_TO_HWA(UDOP_HWA_M1 + (tx * 2U * sizeof(int16_t)));
        p.source.srcAcnt                      = (uint16_t)(g->numLoops - 1U);
        p.source.srcAIdx                      = (int16_t)(g->numTx * 2U * sizeof(int16_t));
        p.source.srcBcnt                      = (uint16_t)(g->numRangeBins - 1U);
        p.source.srcBIdx                      = (int16_t)(g->numChirps * 2U * sizeof(int16_t));
        p.source.srcRealComplex               = HWA_SAMPLES_FORMAT_COMPLEX;
        p.source.srcWidth                     = HWA_SAMPLES_WIDTH_16BIT;
        p.source.srcSign                      = HWA_SAMPLES_SIGNED;
        p.source.srcScale                     = 8U;
        p.accelModeArgs.fftMode.fftEn         = HWA_FEATURE_BIT_ENABLE;
        p.accelModeArgs.fftMode.fftSize       = (uint8_t)Udop_log2(g->numLoops);
        p.accelModeArgs.fftMode.butterflyScaling = 0U;
        p.accelModeArgs.fftMode.windowEn      = HWA_FEATURE_BIT_ENABLE;
        p.accelModeArgs.fftMode.windowStart   = UDOP_WIN_DOPPLER_OFFSET;
        p.accelModeArgs.fftMode.winSymm       = HWA_FFT_WINDOW_NONSYMMETRIC;
        p.accelModeArgs.fftMode.magLogEn      = HWA_FFT_MODE_MAGNITUDE_ONLY_ENABLED;
        p.accelModeArgs.fftMode.fftOutMode    = HWA_FFT_MODE_OUTPUT_DEFAULT;
        p.complexMultiply.mode                = HWA_COMPLEX_MULTIPLY_MODE_DISABLE;
        p.dest.dstAddr                        = (uint16_t)HWADRV_ADDR_TRANSLATE_CPU_TO_HWA(UDOP_HWA_M2 + (tx * m2TxBytes));
        p.dest.dstAcnt                        = (uint16_t)(g->numLoops - 1U);
        p.dest.dstAIdx                        = (int16_t)sizeof(uint32_t);
        p.dest.dstBIdx                        = (int16_t)(g->numLoops * sizeof(uint32_t));
        p.dest.dstRealComplex                 = HWA_SAMPLES_FORMAT_REAL;
        p.dest.dstWidth                       = HWA_SAMPLES_WIDTH_32BIT;
        p.dest.dstSign                        = HWA_SAMPLES_UNSIGNED;
        p.dest.dstScale                       = 8U;     /* 32-bit output = the 24-bit magnitude, unshifted */
        status  = HWA_configParamSet(gHwaHandle, (uint8_t)(UDOP_PSET_DOPPLER + tx), &p, NULL);
        status |= HWA_disableParamSetInterrupt(gHwaHandle, (uint8_t)(UDOP_PSET_DOPPLER + tx),
                                               HWA_PARAMDONE_INTERRUPT_TYPE_DMA | HWA_PARAMDONE_INTERRUPT_TYPE_CPU);

        /* Same Doppler FFT, but only for ONE range bin and with complex output (phase kept):
         * M3 [tx][doppler] complex int32. Runs right after the magnitude paramsets (immediate trigger);
         * the source row is set per frame (Udop_hwaSetCplxBin). */
        p.triggerMode                         = HWA_TRIG_MODE_IMMEDIATE;
        p.source.srcBcnt                      = 0U;
        p.accelModeArgs.fftMode.magLogEn      = HWA_FFT_MODE_MAGNITUDE_LOG2_DISABLED;
        p.dest.dstAddr                        = (uint16_t)HWADRV_ADDR_TRANSLATE_CPU_TO_HWA(UDOP_HWA_M3 + (tx * g->numLoops * 8U));
        p.dest.dstAIdx                        = (int16_t)(2U * sizeof(int32_t));
        p.dest.dstBIdx                        = 0;
        p.dest.dstRealComplex                 = HWA_SAMPLES_FORMAT_COMPLEX;
        p.dest.dstWidth                       = HWA_SAMPLES_WIDTH_32BIT;
        p.dest.dstSign                        = HWA_SAMPLES_SIGNED;
        p.dest.dstScale                       = 8U;     /* plain 24-bit values */
        if (status == SystemP_SUCCESS)
        {
            status  = HWA_configParamSet(gHwaHandle, (uint8_t)(UDOP_PSET_DOPPLER + g->numTx + tx), &p, NULL);
            status |= HWA_disableParamSetInterrupt(gHwaHandle, (uint8_t)(UDOP_PSET_DOPPLER + g->numTx + tx),
                                                   HWA_PARAMDONE_INTERRUPT_TYPE_DMA | HWA_PARAMDONE_INTERRUPT_TYPE_CPU);
        }
    }
    return status;
}

/* Point the complex paramsets at range bin 'bin' of M1 */
static int32_t Udop_hwaSetCplxBin(const Udop_Geom *g, uint32_t bin)
{
    int32_t  status = SystemP_SUCCESS;
    uint32_t tx;

    for (tx = 0U; tx < g->numTx; tx++)
    {
        status |= HWA_setSourceAddress(gHwaHandle, (uint16_t)(UDOP_PSET_DOPPLER + g->numTx + tx),
                                       HWADRV_ADDR_TRANSLATE_CPU_TO_HWA(UDOP_HWA_M1 + (bin * g->numChirps * 2U * sizeof(int16_t)) +
                                                                        (tx * 2U * sizeof(int16_t))));
    }
    return status;
}

/* Derive the processing geometry from the chirp profile, check it against the HWA memory and
 * program windows + paramsets. Called by sensorStart (HWA idle). */
int32_t Udop_hwaConfig(void)
{
    Udop_Geom       *g = &gUdop.geom;
    Udop_Cfg         cfg;
    HWA_CommonConfig cc;
    float            fs, slope, fcHz, lambda, chirpUs, txPeriodUs;
    int32_t          status;

    memset((void *)g, 0, sizeof(*g));
    g->numSamples   = gUdop.profileComCfg.h_NumOfAdcSamples;
    g->numRangeBins = g->numSamples / 2U;
    g->numChirps    = gUdop.chirpsPerFrame;
    g->numTx        = (gUdop.profileComCfg.c_ChirpTxMimoPatSel == UDOP_MIMO_OFF) ? 1U : 2U;
    g->numRx        = gUdop.numRxAntennas;
    g->numLoops     = g->numChirps / g->numTx;
    g->numVa        = g->numTx * g->numRx;
    g->isBpm        = (uint8_t)(gUdop.profileComCfg.c_ChirpTxMimoPatSel == UDOP_MIMO_BPM);

    if ((Udop_isPow2(g->numSamples) == 0U) || (g->numSamples < UDOP_MIN_FFT_SIZE) || (g->numSamples > UDOP_MAX_ADC_SAMPLES))
    {
        CLI_write("Error: HWA chain needs NumOfAdcSamples = power of 2, %u..%u\r\n", UDOP_MIN_FFT_SIZE, UDOP_MAX_ADC_SAMPLES);
        return -1;
    }
    if ((Udop_isPow2(g->numLoops) == 0U) || (g->numLoops < UDOP_MIN_FFT_SIZE) || (g->numLoops > UDOP_MAX_DOPPLER_BINS))
    {
        CLI_write("Error: HWA chain needs chirp loops per frame (chirps / TX) = power of 2, %u..%u (now %u)\r\n",
                  UDOP_MIN_FFT_SIZE, UDOP_MAX_DOPPLER_BINS, g->numLoops);
        return -1;
    }
    if ((g->numSamples * g->numChirps) > UDOP_MAX_SAMPLES_X_CHIRPS)
    {
        CLI_write("Error: samples x chirps = %u, one HWA memory bank holds %u (one RX at a time)\r\n",
                  g->numSamples * g->numChirps, UDOP_MAX_SAMPLES_X_CHIRPS);
        return -1;
    }

    /* Axes: same definitions as the host tools (range_doppler.py rd_axes) */
    fs     = gUdop.adcSampRateMHz * 1.0e6f;
    slope  = gUdop.chirpSlope * 1.0e12f;
    fcHz   = (gUdop.startFreq * 1.0e9f) + (slope * ((((gUdop.profileTimeCfg.h_ChirpAdcStartTime >> 10) +
             (g->numSamples / 2.0f)) / fs)));
    lambda = UDOP_SPEED_OF_LIGHT / fcHz;
    chirpUs = (gUdop.profileTimeCfg.h_ChirpIdleTime + gUdop.profileComCfg.h_ChirpRampEndTime) * 0.1f;
    if ((gUdop.frameCfg.h_NumOfBurstsInFrame > 1U) && (gUdop.frameCfg.h_NumOfChirpsInBurst == g->numTx))
    {
        txPeriodUs = gUdop.burstPeriodUs;           /* same-TX spacing = burst period */
    }
    else
    {
        txPeriodUs = chirpUs * g->numTx;
    }
    g->rangeResM     = (fs / g->numSamples) * UDOP_SPEED_OF_LIGHT / (2.0f * slope);
    g->velResMps     = lambda / (2.0f * g->numLoops * txPeriodUs * 1.0e-6f);
    g->vMaxMps       = lambda / (4.0f * txPeriodUs * 1.0e-6f);
    g->lambdaM       = lambda;
    g->txPeriodUs    = txPeriodUs;
    g->chirpPeriodUs = chirpUs;

    /* Selection defaults that depend on the profile */
    Udop_cfgGet(&cfg);
    if (cfg.rangeBinSet == 0U)
    {
        cfg.rangeBin = (uint16_t)((0.5f / g->rangeResM) + 0.5f);
    }
    if (cfg.rangeBin >= g->numRangeBins)
    {
        if (cfg.rangeBinSet != 0U)
        {
            CLI_write("Error: range bin %u selected, this profile has bins 0..%u\r\n", cfg.rangeBin, g->numRangeBins - 1U);
            return -1;
        }
        cfg.rangeBin = (uint16_t)(g->numRangeBins - 1U);
    }
    if ((cfg.vaMask & ((1U << g->numVa) - 1U)) == 0U)
    {
        CLI_write("Error: antenna mask 0x%x selects none of the %u virtual antennas\r\n", cfg.vaMask, g->numVa);
        return -1;
    }
    Udop_cfgSet(&cfg);
    g->pktBytes = Udop_pktBytes(cfg.outputMode);

    /* HWA: reset, windows, paramsets, common config */
    status = HWA_enable(gHwaHandle, 0U);
    status |= HWA_reset(gHwaHandle);
    status |= Udop_loadHann(g->numSamples, UDOP_WIN_RANGE_OFFSET);
    status |= Udop_loadHann(g->numLoops, UDOP_WIN_DOPPLER_OFFSET);
    if (status == SystemP_SUCCESS)
    {
        status = Udop_hwaParamSets(g);
    }
    if (status == SystemP_SUCCESS)
    {
        memset((void *)&cc, 0, sizeof(cc));
        cc.configMask                 = HWA_COMMONCONFIG_MASK_FFT1DENABLE | HWA_COMMONCONFIG_MASK_TWIDDITHERENABLE |
                                        HWA_COMMONCONFIG_MASK_LFSRSEED;
        cc.fftConfig.fft1DEnable      = HWA_FEATURE_BIT_DISABLE;  /* all four memories owned by the HWA */
        cc.fftConfig.twidDitherEnable = HWA_FEATURE_BIT_ENABLE;   /* TI recommendation */
        cc.fftConfig.lfsrSeed         = 0x1234567U;
        status = HWA_configCommon(gHwaHandle, &cc);
    }
    if (status != SystemP_SUCCESS)
    {
        CLI_write("Error: HWA configuration failed [%d]\r\n", status);
        return -1;
    }
    memset((void *)&gUdop.stats, 0, sizeof(gUdop.stats));
    return 0;
}

int32_t Udop_hwaInit(void)
{
    EDMA_Handle edma = gEdmaHandle[CONFIG_EDMA1];   /* TPCC_B: idle between frames */
    int32_t     status;

    gHwaHandle = HWA_open(CONFIG_HWA0, NULL, &status);
    if (gHwaHandle == NULL)
    {
        return SystemP_FAILURE;
    }
    status = SemaphoreP_constructBinary(&gHwaDoneSem, 0);
    status |= HWA_enableDoneInterrupt(gHwaHandle, Udop_hwaDoneCb, NULL);

    gDmaBase   = EDMA_getBaseAddr(edma);
    gDmaRegion = EDMA_getRegionId(edma);
    status |= EDMA_allocDmaChannel(edma, &gDmaCh);
    status |= EDMA_allocTcc(edma, &gDmaTcc);
    status |= EDMA_allocParam(edma, &gDmaParam);
    if (status == SystemP_SUCCESS)
    {
        /* No interrupt registered for this TCC: completion is polled (IPR), the channel is manual */
        EDMAConfigureChannelRegion(gDmaBase, gDmaRegion, EDMA_CHANNEL_TYPE_DMA, gDmaCh, gDmaTcc, gDmaParam,
                                   UDOP_EDMA_QUEUE);
    }
    return status;
}

/**************************************************************************
 ****************************** Processing ********************************
 **************************************************************************/

/* gUdopWork = range FFT of one RX, [range][chirp] complex int16. Both halves of a complex sample
 * are treated alike, so the HWA I/Q order does not matter here. */
static void Udop_cpuPreDoppler(const Udop_Geom *g, uint8_t clutterRemoval)
{
    uint32_t r, l, t, c, idx;
    uint32_t rowLen = g->numChirps * 2U;
    int16_t *row;
    int32_t  a, b, sum[2], mean[2];

    for (r = 0U; r < g->numRangeBins; r++)
    {
        row = &gUdopWork[r * rowLen];

        if (g->isBpm != 0U)
        {
            /* even chirp = TX0 + TX1, odd chirp = TX0 - TX1 */
            for (l = 0U; l < g->numLoops; l++)
            {
                for (c = 0U; c < 2U; c++)
                {
                    a = row[(4U * l) + c];
                    b = row[(4U * l) + 2U + c];
                    row[(4U * l) + c]      = (int16_t)((a + b) >> 1);
                    row[(4U * l) + 2U + c] = (int16_t)((a - b) >> 1);
                }
            }
        }

        if (clutterRemoval != 0U)
        {
            for (t = 0U; t < g->numTx; t++)
            {
                sum[0] = 0;
                sum[1] = 0;
                for (l = 0U; l < g->numLoops; l++)
                {
                    idx = 2U * ((l * g->numTx) + t);
                    sum[0] += row[idx];
                    sum[1] += row[idx + 1U];
                }
                mean[0] = sum[0] / (int32_t)g->numLoops;
                mean[1] = sum[1] / (int32_t)g->numLoops;
                for (l = 0U; l < g->numLoops; l++)
                {
                    idx = 2U * ((l * g->numTx) + t);
                    row[idx]      = Udop_sat16(row[idx] - mean[0]);
                    row[idx + 1U] = Udop_sat16(row[idx + 1U] - mean[1]);
                }
            }
        }
    }
}

/* Add |X|^2 of one virtual antenna into the range-Doppler map, fftshifting the Doppler axis */
static void Udop_accumulate(const Udop_Geom *g, const uint32_t *mag, float *rd)
{
    uint32_t r, k;
    uint32_t n    = g->numLoops;
    uint32_t half = n / 2U;
    float    v;

    for (r = 0U; r < g->numRangeBins; r++)
    {
        const uint32_t *m   = &mag[r * n];
        float          *dst = &rd[r * n];

        for (k = 0U; k < n; k++)
        {
            v = (float)m[k];
            dst[(k + half) & (n - 1U)] += v * v;
        }
    }
}

/* Range bin of the strongest moving target: most power outside the zero-velocity bins */
static uint16_t Udop_trackPeak(const Udop_Geom *g, const float *rd, uint16_t minBin, uint16_t prevBin)
{
    uint32_t r, k;
    uint32_t n    = g->numLoops;
    uint32_t half = n / 2U;
    float    e, best = 0.0f;
    uint16_t bestBin = prevBin;

    for (r = minBin; r < g->numRangeBins; r++)
    {
        e = 0.0f;
        for (k = 0U; k < n; k++)
        {
            if ((k + UDOP_TRACK_ZERO_GUARD < half) || (k > half + UDOP_TRACK_ZERO_GUARD))
            {
                e += rd[(r * n) + k];
            }
        }
        if (e > best)
        {
            best    = e;
            bestBin = (uint16_t)r;
        }
    }
    return bestBin;
}

int32_t Udop_processFrame(const int16_t *adcFrame, uint8_t *pkt, uint32_t frameIdx)
{
    const Udop_Geom   *g   = &gUdop.geom;
    Udop_PacketHeader *hdr = (Udop_PacketHeader *)pkt;
    float             *col;
    float             *rd  = gUdopRd;
    uint8_t           *tail;
    Udop_CplxHeader   *cplxHdr;
    float             *cplxOut;
    Udop_Cfg           cfg;
    uint32_t           rx, tx, r, k, va, vaMask, rxMask, cplxOn, cplxPkt, cplxBin;
    uint32_t           n      = g->numLoops;
    uint32_t           rdLen  = g->numRangeBins * n;
    uint32_t           m1Bytes = g->numRangeBins * g->numChirps * 2U * sizeof(int16_t);
    uint32_t           m2Bytes = g->numTx * rdLen * sizeof(uint32_t);
    uint32_t           hwaUs = 0U;
    uint32_t           lo, hi, pk;
    uint8_t            needCpu;
    int32_t            status = SystemP_SUCCESS;
    uint64_t           t0 = ClockP_getTimeUsec();
    uint64_t           ts;
    uint32_t           lat[DIAG_LAT_POST + 1];  /* stage times of this frame, all RX */
    float              sum, wsum, pmax;

    memset(lat, 0, sizeof(lat));

    Udop_cfgGet(&cfg);
    vaMask  = cfg.vaMask & ((1UL << g->numVa) - 1U);
    needCpu = (uint8_t)((cfg.clutterRemoval != 0U) || (g->isBpm != 0U));
    memset((void *)rd, 0, rdLen * sizeof(float));

    /* Packet tail: [map] [complex header + complex block] */
    if (UDOP_OUT_HAS_COLUMN(cfg.outputMode))
    {
        col  = (float *)&pkt[UDOP_PKT_HEADER_BYTES];
        tail = &pkt[UDOP_PKT_HEADER_BYTES + (4U * n)];
    }
    else
    {
        col  = gUdopCol;                            /* computed (stats, tracking) but not sent */
        tail = &pkt[UDOP_PKT_HEADER_BYTES];
    }
    cplxPkt = UDOP_OUT_HAS_CPLX(cfg.outputMode) ? 1U : 0U;
    cplxOn  = ((cplxPkt != 0U) || (gUdopCplxTapOn != 0U)) ? 1U : 0U;
    cplxHdr = (Udop_CplxHeader *)&tail[UDOP_OUT_HAS_MAP(cfg.outputMode) ? (4U * rdLen) : 0U];
    cplxOut = (cplxPkt != 0U) ? (float *)&((uint8_t *)cplxHdr)[UDOP_PKT_CPLX_HDR_BYTES] : gUdopCplxTap;
    gUdopCplxLast = NULL;
    cplxBin = (cfg.rangeBin < g->numRangeBins) ? cfg.rangeBin : (g->numRangeBins - 1U);
    if (cplxOn != 0U)
    {
        status = Udop_hwaSetCplxBin(g, cplxBin);    /* bin of this frame (tracking: last frame's pick) */
    }

    for (rx = 0U; (rx < g->numRx) && (status == SystemP_SUCCESS); rx++)
    {
        rxMask = 0U;
        for (tx = 0U; tx < g->numTx; tx++)
        {
            rxMask |= vaMask & (1UL << ((tx * g->numRx) + rx));
        }
        if ((rxMask == 0U) && (cplxOn == 0U))
        {
            continue;                               /* no selected virtual antenna on this RX */
        }

        /* 1. ADC samples of this RX: [chirp][rx][sample] -> M0 [chirp][sample] */
        ts = ClockP_getTimeUsec();
        status = Udop_dmaCopy(UDOP_HWA_M0, (uint32_t)&adcFrame[rx * g->numSamples],
                              (uint16_t)(g->numSamples * sizeof(int16_t)), (uint16_t)g->numChirps,
                              (int16_t)gUdop.bytesPerChirp, (int16_t)(g->numSamples * sizeof(int16_t)));
        lat[DIAG_LAT_ADC_DMA] += Udop_lapUs(&ts);
        /* 2. range FFT -> M1 [range][chirp] */
        if (status == SystemP_SUCCESS)
        {
            status = Udop_hwaRun(UDOP_PSET_RANGE, UDOP_PSET_RANGE, &hwaUs);
        }
        lat[DIAG_LAT_RANGE_FFT] += Udop_lapUs(&ts);
        /* 3. BPM decode / static clutter removal on the M4F */
        if ((status == SystemP_SUCCESS) && (needCpu != 0U))
        {
            status = Udop_dmaCopy((uint32_t)gUdopWork, UDOP_HWA_M1, (uint16_t)m1Bytes, 1U, 0, 0);
            if (status == SystemP_SUCCESS)
            {
                Udop_cpuPreDoppler(g, cfg.clutterRemoval);
                status = Udop_dmaCopy(UDOP_HWA_M1, (uint32_t)gUdopWork, (uint16_t)m1Bytes, 1U, 0, 0);
            }
        }
        lat[DIAG_LAT_CLUTTER] += Udop_lapUs(&ts);
        /* 4. Doppler FFT + magnitude of every TX -> M2 [tx][range][doppler]
         *    (+ complex Doppler FFT of the selected bin -> M3 [tx][doppler]) */
        if (status == SystemP_SUCCESS)
        {
            status = Udop_hwaRun(UDOP_PSET_DOPPLER,
                                 (uint8_t)(UDOP_PSET_DOPPLER + (g->numTx * ((cplxOn != 0U) ? 2U : 1U)) - 1U), &hwaUs);
        }
        lat[DIAG_LAT_DOPPLER_FFT] += Udop_lapUs(&ts);
        if (status == SystemP_SUCCESS)
        {
            status = Udop_dmaCopy((uint32_t)gUdopMag, UDOP_HWA_M2, (uint16_t)m2Bytes, 1U, 0, 0);
        }
        if ((status == SystemP_SUCCESS) && (cplxOn != 0U))
        {
            status = Udop_dmaCopy((uint32_t)gUdopCplx, UDOP_HWA_M3, (uint16_t)(g->numTx * n * 8U), 1U, 0, 0);
            /* -> packet [doppler (fftshifted)][tx][rx][re, im] float; the HWA stores imag first */
            for (tx = 0U; (tx < g->numTx) && (status == SystemP_SUCCESS); tx++)
            {
                for (k = 0U; k < n; k++)
                {
                    uint32_t o = ((((k + (n / 2U)) & (n - 1U)) * g->numTx + tx) * g->numRx + rx) * 2U;
                    cplxOut[o]      = (float)gUdopCplx[((tx * n) + k) * 2U + 1U];
                    cplxOut[o + 1U] = (float)gUdopCplx[((tx * n) + k) * 2U];
                }
            }
        }
        lat[DIAG_LAT_COPY_OUT] += Udop_lapUs(&ts);
        /* 5. non-coherent sum of the selected virtual antennas */
        for (tx = 0U; (tx < g->numTx) && (status == SystemP_SUCCESS); tx++)
        {
            va = (tx * g->numRx) + rx;
            if ((vaMask & (1UL << va)) != 0U)
            {
                Udop_accumulate(g, &gUdopMag[tx * rdLen], rd);
            }
        }
        lat[DIAG_LAT_ACCUM] += Udop_lapUs(&ts);
    }
    ts = ClockP_getTimeUsec();

    /* Range bin selection: fixed, or the strongest moving target */
    if (cfg.trackEnable != 0U)
    {
        uint16_t minBin = (uint16_t)((cfg.trackMinM / g->rangeResM) + 0.5f);
        uint16_t bin    = Udop_trackPeak(g, rd, minBin, cfg.rangeBin);
        uintptr_t key = HwiP_disable();
        if (gUdop.cfg.trackEnable != 0U)
        {
            gUdop.cfg.rangeBin = bin;               /* keep it when tracking is switched off */
        }
        HwiP_restore(key);
        cfg.rangeBin = bin;
    }
    lo = (cfg.rangeBin > cfg.halfWidth) ? (uint32_t)(cfg.rangeBin - cfg.halfWidth) : 0U;
    hi = (uint32_t)cfg.rangeBin + cfg.halfWidth;
    if (hi >= g->numRangeBins)
    {
        hi = g->numRangeBins - 1U;
    }

    /* Micro-Doppler column = sum of the selected range rows of the map */
    pk   = n / 2U;
    pmax = -1.0f;
    sum  = 0.0f;
    wsum = 0.0f;
    for (k = 0U; k < n; k++)
    {
        float p = 0.0f;
        for (r = lo; r <= hi; r++)
        {
            p += rd[(r * n) + k];
        }
        col[k] = p;
        if (p > pmax)
        {
            pmax = p;
            pk   = k;
        }
        sum  += p;
        wsum += p * ((float)k - (float)(n / 2U));
    }

    if (UDOP_OUT_HAS_MAP(cfg.outputMode))
    {
        memcpy((void *)tail, (const void *)rd, rdLen * sizeof(float));
    }
    if ((cplxOn != 0U) && (status == SystemP_SUCCESS))
    {
        gUdopCplxLast = cplxOut;
    }
    if (cplxPkt != 0U)
    {
        cplxHdr->rangeBin       = cplxBin;
        cplxHdr->numDopplerBins = n;
        cplxHdr->numTx          = g->numTx;
        cplxHdr->numRx          = g->numRx;
    }

    lat[DIAG_LAT_POST]         = Udop_lapUs(&ts);
    gUdop.stats.procTimeUs     = (uint32_t)(ts - t0);
    gUdop.stats.hwaTimeUs      = hwaUs;
    if (status == SystemP_SUCCESS)
    {
        for (k = 0U; k <= (uint32_t)DIAG_LAT_POST; k++)
        {
            Diag_latAdd((Diag_LatId)k, lat[k]);
        }
        Diag_latAdd(DIAG_LAT_FRAME, gUdop.stats.procTimeUs);
        Diag_latAdd(DIAG_LAT_HWA, hwaUs);
    }
    if (gUdop.stats.procTimeUs > gUdop.stats.procTimeMaxUs)
    {
        gUdop.stats.procTimeMaxUs = gUdop.stats.procTimeUs;
    }
    gUdop.stats.lastBinLo      = (uint16_t)lo;
    gUdop.stats.lastBinHi      = (uint16_t)hi;
    gUdop.stats.lastPeakVelMps = ((float)pk - (float)(n / 2U)) * g->velResMps;
    gUdop.stats.lastPeakPowDb  = (pmax > 0.0f) ? (10.0f * log10f(pmax)) : -999.0f;
    gUdop.stats.lastCentroidMps = (sum > 0.0f) ? ((wsum / sum) * g->velResMps) : 0.0f;

    hdr->magic          = UDOP_PKT_MAGIC0;
    hdr->version        = (UDOP_PKT_VERSION << 16) | UDOP_PKT_HEADER_BYTES;
    hdr->frameIdx       = frameIdx;
    hdr->payloadBytes   = Udop_pktBytes(cfg.outputMode) - UDOP_PKT_HEADER_BYTES;
    hdr->numDopplerBins = n;
    hdr->numRangeBins   = g->numRangeBins;
    hdr->rangeBinLo     = lo;
    hdr->rangeBinHi     = hi;
    hdr->vaMask         = vaMask;
    hdr->flags          = ((cfg.clutterRemoval != 0U) ? UDOP_FLAG_CLUTTER_REMOVED : 0U) |
                          ((cfg.trackEnable != 0U) ? UDOP_FLAG_TRACKING : 0U) |
                          (UDOP_OUT_HAS_MAP(cfg.outputMode) ? UDOP_FLAG_RD_MAP : 0U) |
                          ((cplxPkt != 0U) ? UDOP_FLAG_CPLX : 0U) |
                          (UDOP_OUT_HAS_COLUMN(cfg.outputMode) ? 0U : UDOP_FLAG_NO_COLUMN) |
                          ((g->isBpm != 0U) ? UDOP_FLAG_BPM_DECODED : 0U);
    hdr->rangeResM      = g->rangeResM;
    hdr->velResMps      = g->velResMps;
    hdr->procTimeUs     = gUdop.stats.procTimeUs;
    hdr->overrunCnt     = gUdop.overrunCnt;
    hdr->droppedCnt     = gUdop.droppedCnt;
    hdr->hwaTimeUs      = hwaUs;
    return status;
}

/**************************************************************************
 ******************************* Self-test ********************************
 **************************************************************************/

/* Self-test scene (test/hw_selftest.py builds the same frame in numpy): */
#define UDOP_ST_TARGET_AMP      (200.0f)
#define UDOP_ST_CLUTTER_AMP     (300.0f)
#define UDOP_ST_CLUTTER_M       (0.3f)
#define UDOP_ST_DC              (12.0f)

/* cos(2 pi x) with x reduced to [0, 1) first, so large phases keep float precision */
static float Udop_cos2pi(float cycles)
{
    return cosf(6.28318530718f * (cycles - floorf(cycles)));
}

/* One real ADC sample of a point reflector at range r (m) for virtual antenna (tx, rx) */
static float Udop_stTone(const Udop_Geom *g, float r, float amp, uint32_t n, uint32_t tx, uint32_t rx)
{
    float fbCycles = (2.0f * gUdop.chirpSlope * 1.0e12f * r / UDOP_SPEED_OF_LIGHT) * ((float)n / (gUdop.adcSampRateMHz * 1.0e6f));
    float rCycles  = 2.0f * r / g->lambdaM;
    float vaCycles = ((0.7f * (float)rx) + (1.3f * (float)tx)) / 6.28318530718f;

    return amp * Udop_cos2pi(fbCycles + rCycles + vaCycles);
}

/* Synthetic frame (moving target + static clutter + DC) in the ADC buffer -> the real HWA chain ->
 * checks the micro-Doppler peak and the range-Doppler peak. Needs the chirp profile but no front end. */
int32_t Udop_selfTest(float rangeM, float velMps, uint8_t printColumn)
{
    const Udop_Geom   *g   = &gUdop.geom;
    int16_t           *adc = Udop_adcBuf();
    uint8_t           *pkt = Udop_pktBuf();
    Udop_PacketHeader *hdr = (Udop_PacketHeader *)pkt;
    const float       *col = (const float *)&pkt[UDOP_PKT_HEADER_BYTES];
    const float       *rd  = gUdopRd;
    uint32_t           c, rx, n, k, r, loop, k2, tx;
    Udop_Cfg           cfgSaved, cfgSt;
    const float       *cpx;
    uint32_t           cbin;
    float              cerr = 0.0f, cref = 0.0f;
    uint32_t           pkCol = 0U, pkRd = 0U, lost = 0U;
    float              t[2], x, vPk, vRd;
    int32_t            status;
    uint8_t            ok;

    for (c = 0U; c < g->numChirps; c++)
    {
        loop = c / g->numTx;
        k2   = c % g->numTx;                        /* chirp of the loop: TDM = TX index, BPM = phase */
        for (tx = 0U; tx < 2U; tx++)
        {
            /* chirp time; BPM: both TX are on in every chirp */
            t[tx] = ((float)loop * g->txPeriodUs + (float)k2 * g->chirpPeriodUs) * 1.0e-6f;
        }
        for (rx = 0U; rx < g->numRx; rx++)
        {
            for (n = 0U; n < g->numSamples; n++)
            {
                x = UDOP_ST_DC;
                if (g->isBpm != 0U)
                {
                    float s0 = Udop_stTone(g, rangeM + velMps * t[0], UDOP_ST_TARGET_AMP, n, 0U, rx) +
                               Udop_stTone(g, UDOP_ST_CLUTTER_M, UDOP_ST_CLUTTER_AMP, n, 0U, rx);
                    float s1 = Udop_stTone(g, rangeM + velMps * t[1], UDOP_ST_TARGET_AMP, n, 1U, rx) +
                               Udop_stTone(g, UDOP_ST_CLUTTER_M, UDOP_ST_CLUTTER_AMP, n, 1U, rx);
                    x += (k2 == 0U) ? (s0 + s1) : (s0 - s1);
                }
                else
                {
                    x += Udop_stTone(g, rangeM + velMps * t[0], UDOP_ST_TARGET_AMP, n, k2, rx) +
                         Udop_stTone(g, UDOP_ST_CLUTTER_M, UDOP_ST_CLUTTER_AMP, n, k2, rx);
                }
                x = floorf(x + 0.5f);
                x = (x > 2047.0f) ? 2047.0f : ((x < -2048.0f) ? -2048.0f : x);
                adc[(c * g->numRx * g->numSamples) + (rx * g->numSamples) + n] = (int16_t)x;
                if (((volatile int16_t *)adc)[(c * g->numRx * g->numSamples) + (rx * g->numSamples) + n] != (int16_t)x)
                {
                    lost++;                         /* the store did not stick */
                }
            }
        }
    }

    if (lost != 0U)
    {
        /* Seen after a debugger load without the RAM memory-init of the ROM loader: RAM words with an
         * invalid ECC code drop the CPU's sub-word stores (test/load_run.js initializes the RAM) */
        CLI_write("udopSelfTest: %u samples did not stick in RAM (uninitialized ECC RAM?)\r\n", lost);
    }

    /* Run with the complex block on, to check it against the magnitude path */
    Udop_cfgGet(&cfgSaved);
    cfgSt = cfgSaved;
    cfgSt.outputMode = (uint8_t)((cfgSt.outputMode & UDOP_OUT_RD_MAP) | UDOP_OUT_CPLX);   /* column in the packet */
    Udop_cfgSet(&cfgSt);
    status = Udop_processFrame(adc, pkt, 0U);
    Udop_cfgSet(&cfgSaved);
    cbin = ((const Udop_CplxHeader *)&pkt[UDOP_PKT_HEADER_BYTES + (4U * g->numLoops) +
            (((cfgSt.outputMode & UDOP_OUT_RD_MAP) != 0U) ? (4U * g->numRangeBins * g->numLoops) : 0U)])->rangeBin;
    cpx  = (const float *)&pkt[UDOP_PKT_HEADER_BYTES + (4U * g->numLoops) +
            (((cfgSt.outputMode & UDOP_OUT_RD_MAP) != 0U) ? (4U * g->numRangeBins * g->numLoops) : 0U) +
            UDOP_PKT_CPLX_HDR_BYTES];
    for (k = 0U; k < g->numLoops; k++)
    {
        float pw = 0.0f;
        for (r = 0U; r < g->numVa; r++)              /* r = virtual antenna tx * numRx + rx */
        {
            if ((cfgSt.vaMask & (1UL << r)) != 0U)
            {
                const float *v = &cpx[((k * g->numVa) + r) * 2U];
                pw += (v[0] * v[0]) + (v[1] * v[1]);
            }
        }
        cerr += fabsf(pw - rd[(cbin * g->numLoops) + k]);
        cref += rd[(cbin * g->numLoops) + k];
    }
    cerr = (cref > 0.0f) ? (cerr / cref) : 1.0f;

    for (k = 0U; k < g->numLoops; k++)
    {
        pkCol = (col[k] > col[pkCol]) ? k : pkCol;
    }
    for (r = 0U; r < (g->numRangeBins * g->numLoops); r++)
    {
        pkRd = (rd[r] > rd[pkRd]) ? r : pkRd;
    }
    vPk = ((float)pkCol - (float)(g->numLoops / 2U)) * g->velResMps;
    vRd = ((float)(pkRd % g->numLoops) - (float)(g->numLoops / 2U)) * g->velResMps;
    ok  = (uint8_t)((status == SystemP_SUCCESS) && (lost == 0U) && (cerr < 0.01f) &&
                    (fabsf(vPk - velMps) <= (1.5f * g->velResMps)) &&
                    (fabsf((float)(pkRd / g->numLoops) - (rangeM / g->rangeResM)) <= 1.5f));

    /* Integer-only summary first (does not depend on float formatting) */
    CLI_write("udopSelfTest: status %d hwaErr %u dmaErr %u proc %u us HWA %u us bins %u..%u peakDopplerBin %u "
              "rdPeakRangeBin %u rdPeakDopplerBin %u (of %u)\r\n", status, gUdop.stats.hwaErrCnt, gUdop.stats.dmaErrCnt,
              hdr->procTimeUs, hdr->hwaTimeUs, hdr->rangeBinLo, hdr->rangeBinHi, pkCol, pkRd / g->numLoops,
              pkRd % g->numLoops, g->numLoops);
    CLI_write("udopSelfTest: complex block (bin %u) vs magnitude path: sum|X|^2 rel. error %e\r\n", cbin, (double)cerr);
    if (printColumn != 0U)
    {
        /* complex values of every virtual antenna at the micro-Doppler peak bin (re, im float bits) */
        const uint32_t *cw = (const uint32_t *)&cpx[pkCol * g->numVa * 2U];
        CLI_write("cplx %3u:", pkCol);
        for (r = 0U; r < (2U * g->numVa); r++)
        {
            CLI_write(" %08x", cw[r]);
        }
        CLI_write("\r\n");
    }
    if (printColumn != 0U)
    {
        const uint32_t *w = (const uint32_t *)col;
        for (k = 0U; k < g->numLoops; k += 8U)
        {
            CLI_write("colx %3u: %08x %08x %08x %08x %08x %08x %08x %08x\r\n", k, w[k], w[k + 1U], w[k + 2U],
                      w[k + 3U], w[k + 4U], w[k + 5U], w[k + 6U], w[k + 7U]);
        }
    }

    CLI_write("udopSelfTest: target %.3f m %+.3f m/s, clutter %.2f m | proc %u us, HWA %u us, hwaErr %u dmaErr %u\r\n",
              (double)rangeM, (double)velMps, (double)UDOP_ST_CLUTTER_M, hdr->procTimeUs, hdr->hwaTimeUs,
              gUdop.stats.hwaErrCnt, gUdop.stats.dmaErrCnt);
    CLI_write("udopSelfTest: column bins %u..%u peak %+.3f m/s | range-Doppler peak bin %u (%.3f m) %+.3f m/s\r\n",
              hdr->rangeBinLo, hdr->rangeBinHi, (double)vPk, pkRd / g->numLoops,
              (double)((pkRd / g->numLoops) * g->rangeResM), (double)vRd);
    if ((status == SystemP_SUCCESS) && (fabsf(vPk + velMps) <= (1.5f * g->velResMps)) && (fabsf(velMps) > (2.0f * g->velResMps)))
    {
        CLI_write("udopSelfTest: velocity sign is inverted with respect to the numpy convention\r\n");
    }
    if (printColumn != 0U)
    {
        for (k = 0U; k < g->numLoops; k += 8U)
        {
            CLI_write("col %3u: %.6e %.6e %.6e %.6e %.6e %.6e %.6e %.6e\r\n", k, (double)col[k], (double)col[k + 1U],
                      (double)col[k + 2U], (double)col[k + 3U], (double)col[k + 4U], (double)col[k + 5U],
                      (double)col[k + 6U], (double)col[k + 7U]);
        }
    }
    CLI_write("udopSelfTest: %s\r\n", (ok != 0U) ? "PASS" : "FAIL");
    return (ok != 0U) ? 0 : -1;
}
