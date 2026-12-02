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
 * On-chip micro-Doppler for IWRL6432AOPEVM (MMWAVE-L-SDK 05.05.04.02).
 *
 * Front end, CLI and SPI handshake come from the raw ADC -> SPI streamer
 * (C:\ti\iwrl6432aop_raw_adc_spi). Instead of the raw ADC cube, every frame is
 * processed on the radar hardware accelerator (HWA 1.2, 80 MHz):
 *
 *   ADC frame buffer --EDMA--> HWA: range FFT (Hann) --> clutter removal / BPM decode (M4F)
 *   --> HWA: Doppler FFT (Hann) + magnitude --> M4F: |.|^2 summed over the selected virtual
 *   antennas = range-Doppler power map --> column of the selected range bin(s) = micro-Doppler
 *
 * and only that micro-Doppler column (optionally plus the range-Doppler map) goes out over SPI.
 */

#ifndef UDOP_H
#define UDOP_H

#include <stdint.h>
#include <kernel/dpl/SemaphoreP.h>
#include <control/mmwave/mmwave.h>
#include <mmwavelink/include/rl_device.h>
#include <mmwavelink/include/rl_sensor.h>

/**************************************************************************
 *********************** Build-time configuration *************************
 **************************************************************************/

/*! Bytes reserved for one frame of raw ADC data (input of the HWA chain).
 *  64 samples x (64 loops x 2 TX) chirps x 3 RX x int16 = 49152 bytes (48 KB). */
#ifndef UDOP_FRAME_BUF_BYTES
#define UDOP_FRAME_BUF_BYTES            (64U * 128U * 3U * 2U)
#endif

/*! 1 = apply the built-in 0-1 m TDM profile and start streaming at power-up
 *  (no UART configuration needed). 0 = wait for the .cfg over the CLI UART. */
#ifndef UDOP_AUTOSTART
#define UDOP_AUTOSTART                  (1U)       /* gesture firmware: starts the classifier at power-up */
#endif

/*! 1 = at power-up apply the built-in profile and run udopSelfTest (HWA chain on a synthetic frame,
 *  results on the CLI UART) before the CLI starts. Needs neither RF nor UART input. */
#ifndef UDOP_BOOT_SELFTEST
#define UDOP_BOOT_SELFTEST              (0U)
#endif

/*! Largest single SPI read the FTDI MPSSE host issues. SPI_BUSY toggles per chunk. */
#define UDOP_SPI_MAX_CHUNK_BYTES        (65536U)

/*! SPI clock the host is assumed to use for the timing budget check (TI tools: 15 MHz). */
#ifndef UDOP_SPI_HOST_CLK_HZ
#define UDOP_SPI_HOST_CLK_HZ            (15000000U)
#endif

/*! Time reserved for the HWA chain in the frame idle time when checking a profile (measured on the
 *  EVM for the 0-1 m profile: 8.4 ms, of which HWA 0.5 ms; see
 *  udopStatus, packet header procTimeUs). */
#ifndef UDOP_PROC_BUDGET_MS
#define UDOP_PROC_BUDGET_MS             (10.0f)
#endif

/*! A chunk that the host does not clock out within this time is dropped. */
#ifndef UDOP_SPI_TIMEOUT_MS
#define UDOP_SPI_TIMEOUT_MS             (500U)
#endif

/* Task configuration. Stack sizes are in StackType_t (32-bit) words. */
#define UDOP_CLI_TASK_PRI               (1U)
#define UDOP_STREAM_TASK_PRI            (5U)
#define UDOP_STREAM_TASK_STACK_WORDS    (1024U)
#define UDOP_CLI_RX_TASK_PRI            (6U)     /* above the stream task: keeps a UART read pending */
#define UDOP_CLI_RX_TASK_STACK_WORDS    (256U)

/* ADC sampling: 100 MHz / DigOutputSampRate */
#define UDOP_DIG_SAMP_BASE_MHZ          (100.0f)
#define UDOP_SPEED_OF_LIGHT             (3.0e8f)
#define UDOP_MIN_AOP_FREQ_GHZ           (57.0f)

/* MIMO patterns (T_RL_API_SENS_CHIRP_PROF_COMN_CFG.c_ChirpTxMimoPatSel) */
#define UDOP_MIMO_OFF                   (0U)
#define UDOP_MIMO_TDM                   (1U)
#define UDOP_MIMO_BPM                   (4U)

/**************************************************************************
 ************************ HWA processing limits ***************************
 **************************************************************************/

/* One HWA memory bank (16 KB) holds one RX antenna at every stage:
 *   M0: ADC samples   [chirp][sample]           int16          samples x chirps x 2 B
 *   M1: range FFT     [range bin][chirp]        complex int16  samples/2 x chirps x 4 B
 *   M2: Doppler |FFT| [tx][range bin][doppler]  uint32         samples/2 x chirps x 4 B
 *   M3: Doppler FFT of the selected range bin [tx][doppler] complex int32 (outputMode bit 1)
 * so  numAdcSamples x chirpsPerFrame <= 8192 (64 x 128 for the 0-1 m profile). */
#define UDOP_HWA_BANK_BYTES             (16384U)
#define UDOP_MAX_SAMPLES_X_CHIRPS       (UDOP_HWA_BANK_BYTES / 2U)
#define UDOP_MAX_RANGE_X_DOPPLER        (UDOP_HWA_BANK_BYTES / 4U)   /* one TX of M2 can use the whole bank */
#define UDOP_MIN_FFT_SIZE               (8U)
#define UDOP_MAX_ADC_SAMPLES            (256U)
#define UDOP_MAX_DOPPLER_BINS           (256U)

/* Window RAM (1024 x 32-bit words, Q17): range window first, Doppler window after it */
#define UDOP_WIN_RANGE_OFFSET           (0U)
#define UDOP_WIN_DOPPLER_OFFSET         (UDOP_MAX_ADC_SAMPLES)
#define UDOP_WIN_QFORMAT                (17U)

/**************************************************************************
 ************************* SPI packet format ******************************
 **************************************************************************/

/* One packet per frame, sent as 32-bit SPI words, MSB first (host: read the bytes as big-endian
 * uint32; header fields are those words, the payload is the same words viewed as float32):
 *
 *   Udop_PacketHeader                                       64 bytes
 *   float micro-Doppler [numDopplerBins]                    linear power, fftshifted:
 *                                                           index 0 = -v_max, N/2 = 0 m/s
 *   float range-Doppler [numRangeBins][numDopplerBins]      only if outputMode bit 0, same units
 *   Udop_CplxHeader                                         16 bytes  } only if outputMode bit 1
 *   float complex [numDopplerBins][numTx][numRx][re, im]              } (phase kept, for angle)
 *       = Doppler FFT (Hann) of every virtual antenna at ONE range bin (Udop_CplxHeader.rangeBin),
 *         after clutter removal / BPM decode, fftshifted like the column, raw HWA units
 *         (|.|^2 summed over the antennas = the map row of that bin)
 *
 * outputMode: 0 column, 1 + map, 2 + complex, 3 + map + complex,
 *             4 complex ONLY (header + complex header + complex block; flag UDOP_FLAG_NO_COLUMN).
 * The packet size only depends on the chirp profile and outputMode, never on the live selection,
 * so the host knows how many bytes to clock for every frame. */
#define UDOP_PKT_MAGIC0                 (0x504F4455UL)      /* "UDOP" (little endian) */
#define UDOP_PKT_VERSION                (1U)
#define UDOP_PKT_HEADER_BYTES           (64U)
#define UDOP_PKT_CPLX_HDR_BYTES         (16U)

#define UDOP_OUT_RD_MAP                 (1U << 0)
#define UDOP_OUT_CPLX                   (1U << 1)
#define UDOP_OUT_CPLX_ONLY              (1U << 2)   /* value 4: no column, no map */

/* What a given outputMode sends */
#define UDOP_OUT_HAS_COLUMN(om)         (((om) & UDOP_OUT_CPLX_ONLY) == 0U)
#define UDOP_OUT_HAS_MAP(om)            ((((om) & UDOP_OUT_RD_MAP) != 0U) && UDOP_OUT_HAS_COLUMN(om))
#define UDOP_OUT_HAS_CPLX(om)           (((om) & (UDOP_OUT_CPLX | UDOP_OUT_CPLX_ONLY)) != 0U)

#define UDOP_FLAG_CLUTTER_REMOVED       (1U << 0)
#define UDOP_FLAG_TRACKING              (1U << 1)
#define UDOP_FLAG_RD_MAP                (1U << 2)
#define UDOP_FLAG_BPM_DECODED           (1U << 3)
#define UDOP_FLAG_CPLX                  (1U << 4)
#define UDOP_FLAG_NO_COLUMN             (1U << 5)

#define UDOP_PKT_MAX_BYTES              (UDOP_PKT_HEADER_BYTES + (4U * UDOP_MAX_DOPPLER_BINS) + \
                                         (4U * UDOP_MAX_RANGE_X_DOPPLER) + UDOP_PKT_CPLX_HDR_BYTES + \
                                         (8U * UDOP_MAX_DOPPLER_BINS * 2U * 3U))

/**************************************************************************
 ************************** Data structures *******************************
 **************************************************************************/

typedef struct Udop_PacketHeader_t
{
    uint32_t magic;             /* UDOP_PKT_MAGIC0 */
    uint32_t version;           /* (UDOP_PKT_VERSION << 16) | UDOP_PKT_HEADER_BYTES */
    uint32_t frameIdx;          /* frame counter since sensorStart (starts at 0) */
    uint32_t payloadBytes;      /* bytes following this header */
    uint32_t numDopplerBins;    /* = chirp loops per frame */
    uint32_t numRangeBins;      /* = numAdcSamples / 2 */
    uint32_t rangeBinLo;        /* range bins summed into the micro-Doppler column */
    uint32_t rangeBinHi;
    uint32_t vaMask;            /* virtual antennas summed (bit v = TX v/numRx, RX v%numRx) */
    uint32_t flags;             /* UDOP_FLAG_xxx */
    float    rangeResM;         /* range bin size (m) */
    float    velResMps;         /* Doppler bin size (m/s) */
    uint32_t procTimeUs;        /* HWA + M4F processing time of this frame */
    uint32_t overrunCnt;        /* frames whose processing ran into the next frame */
    uint32_t droppedCnt;        /* frames not processed because SPI was still busy */
    uint32_t hwaTimeUs;         /* HWA time only (sum of all HWA jobs of this frame) */
} Udop_PacketHeader;

/* In front of the complex block (outputMode bit 1) */
typedef struct Udop_CplxHeader_t
{
    uint32_t rangeBin;          /* range bin of the complex data (= rangeBin of the selection at the
                                   start of the frame; with tracking it lags the column by one frame) */
    uint32_t numDopplerBins;
    uint32_t numTx;
    uint32_t numRx;
} Udop_CplxHeader;

/* Micro-Doppler selection. Written by the CLI, snapshot taken by the stream task at every frame. */
typedef struct Udop_Cfg_t
{
    uint16_t rangeBin;          /* centre of the selected range bins */
    uint16_t halfWidth;         /* also sum +/- this many bins */
    uint16_t vaMask;            /* virtual antennas summed into the range-Doppler map */
    float    trackMinM;         /* tracking ignores returns closer than this (m) */
    uint8_t  clutterRemoval;    /* 1 = subtract the mean over the chirp loops (static scene) */
    uint8_t  trackEnable;       /* 1 = rangeBin follows the strongest moving target every frame */
    uint8_t  outputMode;        /* 0 column, 1 + map, 2 + complex, 3 + map + complex, 4 complex only */
    uint8_t  rangeBinSet;       /* rangeBin was chosen by the user (else 0.5 m at sensorStart) */
} Udop_Cfg;

/* Geometry of the HWA chain, derived at sensorStart */
typedef struct Udop_Geom_t
{
    uint32_t numSamples;        /* ADC samples per chirp = range FFT size */
    uint32_t numRangeBins;      /* numSamples / 2 (real ADC) */
    uint32_t numChirps;         /* chirps per frame */
    uint32_t numTx;             /* 1 (MIMO off) or 2 (TDM / BPM) */
    uint32_t numRx;
    uint32_t numLoops;          /* = Doppler FFT size */
    uint32_t numVa;             /* numTx x numRx */
    uint8_t  isBpm;
    float    rangeResM;
    float    velResMps;
    float    vMaxMps;
    float    lambdaM;           /* wavelength at the centre of the ADC window */
    float    txPeriodUs;        /* same-TX chirp spacing (Doppler sampling period) */
    float    chirpPeriodUs;     /* idle + ramp: TX1 chirp starts this much after TX0 */
    uint32_t pktBytes;          /* SPI packet size for the current outputMode */
} Udop_Geom;

typedef struct Udop_Stats_t
{
    uint32_t procTimeUs;        /* last frame */
    uint32_t procTimeMaxUs;
    uint32_t hwaTimeUs;
    uint32_t hwaErrCnt;
    uint32_t dmaErrCnt;
    uint16_t lastBinLo;
    uint16_t lastBinHi;
    float    lastPeakVelMps;    /* velocity of the strongest micro-Doppler bin */
    float    lastPeakPowDb;
    float    lastCentroidMps;   /* power-weighted mean velocity of the column */
} Udop_Stats;

typedef struct Udop_FactoryCalCfg_t
{
    uint8_t  rxGain;            /* dB, 30..40 */
    uint8_t  txBackoffSel;      /* 0.5 dB units */
    bool     atecalibinEfuse;
} Udop_FactoryCalCfg;

typedef struct Udop_MCB_t
{
    /* mmWave control */
    MMWave_Handle                           ctrlHandle;
    MMWave_OpenCfg                          openCfg;
    MMWave_CtrlCfg                          ctrlCfg;
    MMWave_StrtCfg                          startCfg;
    T_RL_API_FECSS_RF_PWR_CFG_CMD           channelCfg;
    T_RL_API_SENS_CHIRP_PROF_COMN_CFG       profileComCfg;
    T_RL_API_SENS_CHIRP_PROF_TIME_CFG       profileTimeCfg;
    T_RL_API_SENS_FRAME_CFG                 frameCfg;
    T_RL_API_FECSS_RUNTIME_TX_CLPC_CAL_CMD  txClpcCalCmd;
    Udop_FactoryCalCfg                      factoryCal;

    /* CLI values kept in engineering units */
    float    chirpSlope;        /* MHz/us */
    float    startFreq;         /* GHz */
    float    burstPeriodUs;
    float    framePeriodMs;
    float    adcSampRateMHz;

    uint8_t  numRxAntennas;
    uint8_t  numTxAntennas;
    uint8_t  isDevAOP;
    uint8_t  adcLoggingMode;
    uint8_t  lowPowerMode;
    uint8_t  sensorStarted;
    uint8_t  openDone;

    /* Derived capture geometry */
    uint32_t bytesPerChirp;
    uint32_t chirpsPerFrame;
    uint32_t bytesPerFrame;     /* raw ADC bytes per frame */

    /* Micro-Doppler */
    Udop_Cfg   cfg;             /* live selection (CLI), guarded with HwiP_disable() */
    Udop_Geom  geom;
    Udop_Stats stats;

    /* Stream state (ISR <-> task) */
    volatile uint8_t  busy;         /* stream task is processing or sending a frame */
    volatile uint8_t  procBusy;     /* stream task is reading the ADC frame buffer */
    volatile uint8_t  spiBusy;      /* packet on the wire */
    volatile uint8_t  stopReq;
    volatile uint8_t  cliWriting;   /* CLI UART output in progress (stream task defers SPI) */
    volatile uint8_t  frameReady;   /* the frame buffer holds a frame for the stream task */
    volatile uint8_t  spiOut;       /* 1 = send the packet over SPI (udopSpi), 0 = gesture only (no host needed) */
    volatile uint8_t  autoStopReq;  /* NumOfFrames reached: stream task stops the sensor */
    uint32_t          numFramesReq; /* NumOfFrames from frameCfg (0 = infinite); the front end
                                       always runs infinite frames, see Udop_sensorStop() */
    SemaphoreP_Object ctrlLock;     /* serializes sensorStart / sensorStop (CLI vs stream task) */
    volatile uint32_t readyFrameNum;/* frame counter of the frame in the buffer */
    volatile uint32_t frameStartCnt;
    volatile uint32_t framesCaptured;
    volatile uint32_t framesProcessed;
    volatile uint32_t framesSent;
    volatile uint32_t overrunCnt;
    volatile uint32_t droppedCnt;
    volatile uint32_t spiErrCnt;

    SemaphoreP_Object frameReadySem;
} Udop_MCB;

extern Udop_MCB gUdop;

/**************************************************************************
 ***************************** Prototypes *********************************
 **************************************************************************/

/* udop_app.c */
void    Udop_main(void *args);
int32_t Udop_sensorStart(void);
int32_t Udop_sensorStop(void);
int32_t Udop_sensorAutoStop(void);
void    Udop_printSummary(void);
float   Udop_rangeResM(void);
void    Udop_captureGeometry(void);

/* udop_stream.c */
void    Udop_streamInit(void);
int32_t Udop_streamArm(void);
void    Udop_streamDisarm(void);
void    Udop_busyHigh(void);
int16_t *Udop_adcBuf(void);
uint8_t *Udop_pktBuf(void);

/* udop_hwa.c */
int32_t Udop_hwaInit(void);
int32_t Udop_hwaConfig(void);
int32_t Udop_processFrame(const int16_t *adcFrame, uint8_t *pkt, uint32_t frameIdx);
int32_t Udop_selfTest(float rangeM, float velMps, uint8_t printColumn);
void    Udop_cfgDefaults(Udop_Cfg *cfg);
void    Udop_cfgGet(Udop_Cfg *cfg);
void    Udop_cfgSet(const Udop_Cfg *cfg);
uint32_t Udop_pktBytes(uint32_t outputMode);
void    Udop_setCplxTap(uint8_t on);    /* compute the complex bin every frame, also if not in the packet */
const float *Udop_cplxLast(void);       /* complex block of the last frame [N][numTx][numRx][re, im] or NULL */

/* udop_cli.c */
void    Udop_cliInit(void);
void    Udop_cliRun(void);
void    CLI_write(const char *format, ...);
int32_t Udop_cliExecuteLine(char *line);

#endif /* UDOP_H */
