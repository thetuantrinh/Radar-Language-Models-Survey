/* Bring-up diagnostics: fault capture + breadcrumbs (see diag.c) */
#ifndef DIAG_H
#define DIAG_H

#include <stdint.h>

typedef struct Diag_Info_t
{
    uint32_t magic;         /* 0xD1A60001 once Diag_init ran */
    uint32_t stage;         /* breadcrumb of the code under test */
    uint32_t stageCount;    /* times the last stage was reached */
    uint32_t faultCount;
    uint32_t faultIpsr;     /* 2 NMI, 3 HardFault, 4 MemManage, 5 BusFault, 6 UsageFault */
    uint32_t faultPc;
    uint32_t faultLr;
    uint32_t faultXpsr;
    uint32_t faultSp;
    uint32_t faultExcLr;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t mmfar;
    uint32_t bfar;
} Diag_Info;

extern volatile Diag_Info gDiag;

/* Latency statistics (wall clock, ClockP_getTimeUsec, microseconds), printed by the CLI command "latency" */
typedef enum Diag_LatId_e
{
    /* radar chain, per frame (the per-RX stages are summed over all RX of the frame) */
    DIAG_LAT_ADC_DMA = 0,   /* EDMA: ADC frame buffer -> HWA M0 */
    DIAG_LAT_RANGE_FFT,     /* HWA range FFT (trigger -> done interrupt) */
    DIAG_LAT_CLUTTER,       /* EDMA M1 -> RAM, static clutter removal on the M4F, EDMA back */
    DIAG_LAT_DOPPLER_FFT,   /* HWA Doppler FFT + magnitude (+ complex FFT of the selected bin) */
    DIAG_LAT_COPY_OUT,      /* EDMA M2/M3 -> RAM + reordering of the complex bin */
    DIAG_LAT_ACCUM,         /* non-coherent sum of the selected virtual antennas (M4F) */
    DIAG_LAT_POST,          /* range bin pick, micro-Doppler column, packet header */
    DIAG_LAT_FRAME,         /* Udop_processFrame() total */
    DIAG_LAT_HWA,           /* HWA only (both FFTs), part of the rows above */
    DIAG_LAT_ISR_TO_PROC,   /* last chirp in RAM (frame-done ISR) -> processing starts */
    /* classifier, per window */
    DIAG_LAT_WAIT,          /* window handed over -> classifier task runs */
    DIAG_LAT_GATE,          /* noise gate + scale (float) */
    DIAG_LAT_QUANT,         /* float -> int8 model input */
    DIAG_LAT_NET,           /* int8 network forward */
    DIAG_LAT_PRED,          /* gate + quantize + network + dequantize/argmax */
    DIAG_LAT_E2E,           /* last chirp of the window in RAM -> prediction ready */
    /* M1 matcher */
    DIAG_LAT_MATCH,         /* M1: embedding normalization + cosine match against the label bank */
    DIAG_LAT_SPARE,         /* unused */
    DIAG_LAT_COUNT
} Diag_LatId;

typedef struct Diag_Lat_t
{
    uint32_t n;
    uint32_t minUs;
    uint32_t maxUs;
    uint32_t lastUs;
    uint64_t sumUs;
} Diag_Lat;

extern volatile uint64_t gDiagFrameDoneUs;  /* time of the last frame-done ISR */

void Diag_latAdd(Diag_LatId id, uint32_t us);
void Diag_latReset(void);
void Diag_latGet(Diag_Lat *out);            /* snapshot of all DIAG_LAT_COUNT entries */

void Diag_init(void);

static inline void Diag_stage(uint32_t s)
{
    gDiag.stage = s;
    gDiag.stageCount++;
}

#endif /* DIAG_H */
