/*
 * M1 contrastive radar-text matching on the micro-Doppler stream of the IWRL6432 (Cortex-M4F).
 *
 *   stream task (every frame)     M1_onFrame(): complex bins of the selected range bin -> 20-frame ring;
 *                                 every <hop> frames the window is copied out and the task posted
 *   M1 task (below the stream)    noise gate + scale (gest_core.c, as the deployed gesture model)
 *                                 -> int8 encoder (CMSIS-NN, model/model.c) -> 64-dim embedding
 *                                 -> cosine similarity to the label bank (m1_core.c) -> "M1 ..." line
 *
 * Measurement commands (hardware/README.md, E1): m1Bench (latency), m1Energy (INA228 charge/energy),
 * m1SelfTest (bit-exactness of the int8 encoder against the PC simulator), m1Label (offline-extended
 * vocabulary), inaStatus.
 */
#ifndef M1_H
#define M1_H

#include <stdint.h>

#include "udop.h"
#include "gest_cfg.h"

#define M1_TASK_PRI             (4U)        /* below the stream task (5), above the CLI (1) */
#define M1_TASK_STACK_WORDS     (1024U)
#define M1_TLM_TASK_PRI         (2U)
#define M1_TLM_TASK_STACK_WORDS (512U)

#define M1_PRINT_OFF            (0U)
#define M1_PRINT_ALL            (1U)        /* best + second label, cosines, timing */
#define M1_PRINT_TOP            (2U)
#define M1_PRINT_CHANGE         (3U)

typedef struct M1_Cfg_t
{
    uint8_t enable;
    uint8_t hop;
    uint8_t print;
    float   gateDb;
} M1_Cfg;

typedef struct M1_Stats_t
{
    uint32_t windows;
    uint32_t inferences;
    uint32_t skippedBusy;
    uint32_t gaps;
    uint32_t errors;
    uint32_t lastFrame;
    int32_t  lastLabel;
    float    lastCos;
    float    lastProb;
    uint32_t lastKept;
    uint32_t lastGateUs;
    uint32_t lastQuantUs;
    uint32_t lastNetUs;
    uint32_t lastMatchUs;
    uint32_t maxTotalUs;
} M1_Stats;

void    M1_init(void);
void    M1_onFrame(uint32_t frameIdx, const float *cplx, const Udop_Geom *g);
void    M1_printInfo(void);

int32_t M1_cliCfg(int32_t argc, char *argv[]);
int32_t M1_cliStatus(int32_t argc, char *argv[]);
int32_t M1_cliBench(int32_t argc, char *argv[]);
int32_t M1_cliSelfTest(int32_t argc, char *argv[]);
int32_t M1_cliLabel(int32_t argc, char *argv[]);
int32_t M1_cliLabelDel(int32_t argc, char *argv[]);
int32_t M1_cliBank(int32_t argc, char *argv[]);
int32_t M1_cliEnergy(int32_t argc, char *argv[]);
int32_t M1_cliIna(int32_t argc, char *argv[]);
int32_t M1_cliUart(int32_t argc, char *argv[]);
int32_t M1_cliSpi(int32_t argc, char *argv[]);

#endif /* M1_H */
