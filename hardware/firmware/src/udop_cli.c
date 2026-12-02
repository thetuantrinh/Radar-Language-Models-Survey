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
 * Minimal UART CLI. Accepts the same chirp/frame commands and the same
 * "echo / Done / prompt" format as the SDK demos, so TI .cfg files work unchanged
 * (processing-chain commands of the mmwave/MPD demos are accepted and ignored).
 *
 * Micro-Doppler commands choose WHERE in the range-Doppler map the micro-Doppler is taken:
 *   udopCfg <rangeBin> <halfWidth> <vaMask> <clutterRemoval> <outputMode 0..4> (.cfg file)
 *   udopRangeBin <bin> [halfWidth]        live, also while streaming
 *   udopRange <metres> [halfWidth]        live, same by distance
 *   udopTrack <0|1> [minRange m]          live, follow the strongest moving target
 *   udopStatus                            selection, last column, timing, counters
 */

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/SemaphoreP.h>
#include <drivers/uart.h>

#include "FreeRTOS.h"
#include "task.h"
#include <common/syscommon.h>
#include <drivers/hw_include/cslr_soc.h>

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"

#include "udop.h"
#include "m1.h"
#include "gest_cfg.h"
#include "diag.h"

#define CLI_MAX_ARGS        (40U)
#define CLI_LINE_BUF_SIZE   (256U)
#define CLI_PROMPT          "mmwDemo:/>"

/* Front-end clock used for frame periodicity (40 MHz XTAL) */
#define UDOP_XTAL_HZ     (40000000.0f)

#define SDK_VERSION_STRING  "05.05.04.02"

typedef int32_t (*CLI_CmdHandler)(int32_t argc, char *argv[]);

typedef struct
{
    const char     *cmd;
    const char     *help;
    CLI_CmdHandler  fxn;
} CLI_CmdEntry;

/**************************************************************************
 ****************************** UART I/O **********************************
 **************************************************************************/

/* CLI output (formatting + polled UART) while an SPI frame is being clocked out starves the
 * MCSPI DMA (TX underflow -> the frame is lost). The CLI first claims cliWriting (the stream
 * task then defers the next transfer), then waits for a transfer in flight to finish. */
/* A packet takes < 5 ms at 15 MHz. If SPI is still busy after this, no host is reading (the
 * transfer only waits for its timeout) and nothing is lost by printing anyway. */
#define CLI_SPI_HOLD_MAX_MS     (40U)

#define CLI_RX_RING_SIZE        (512U)

static volatile uint8_t  gCliRxRing[CLI_RX_RING_SIZE];
static volatile uint32_t gCliRxHead;
static volatile uint32_t gCliRxTail;
static volatile uint32_t gCliRxOverflow;
static volatile uint32_t gCliRxErrors;
static SemaphoreP_Object gCliRxSem;     /* counts bytes in the ring */
static SemaphoreP_Object gCliTxLock;    /* one UART write at a time */
static TaskHandle_t      gCliRxTask;
static StaticTask_t      gCliRxTaskObj;
static StackType_t       gCliRxTaskStack[UDOP_CLI_RX_TASK_STACK_WORDS] __attribute__((aligned(32)));

static void CLI_outputBegin(void)
{
    uint32_t waitMs;

    gUdop.cliWriting = 1U;
    for (waitMs = 0U; (gUdop.spiBusy != 0U) && (waitMs < CLI_SPI_HOLD_MAX_MS); waitMs++)
    {
        ClockP_usleep(1000U);
    }
}

static void CLI_outputEnd(void)
{
    gUdop.cliWriting = 0U;
}

void CLI_write(const char *format, ...)
{
    va_list          arg;
    char             msg[256];
    int32_t          len;
    UART_Transaction trans;

    CLI_outputBegin();
    va_start(arg, format);
    len = vsnprintf(&msg[0], sizeof(msg), format, arg);
    va_end(arg);
    if (len > 0)
    {
        if (len > (int32_t)(sizeof(msg) - 1U))
        {
            len = (int32_t)(sizeof(msg) - 1U);
        }
        UART_Transaction_init(&trans);
        trans.buf   = &msg[0];
        trans.count = (uint32_t)len;
        /* CLI task and stream task (auto stop message) both print: one UART write at a time */
        SemaphoreP_pend(&gCliTxLock, SystemP_WAIT_FOREVER);
        (void)UART_write(gUartHandle[CONFIG_UART0], &trans);
        SemaphoreP_post(&gCliTxLock);
    }
    CLI_outputEnd();
}

static void CLI_putc(uint8_t c)
{
    UART_Transaction trans;

    /* Echo is NOT gated (one byte of UART traffic does not disturb the SPI DMA) */
    UART_Transaction_init(&trans);
    trans.buf   = &c;
    trans.count = 1U;
    SemaphoreP_pend(&gCliTxLock, SystemP_WAIT_FOREVER);
    (void)UART_write(gUartHandle[CONFIG_UART0], &trans);
    SemaphoreP_post(&gCliTxLock);
}

/* UART receive. The UART (SCI) holds only ~2 characters, i.e. ~170 us at 115200 baud, while the
 * stream task keeps the CPU for several ms per frame (HWA chain). A small task ABOVE the stream
 * task therefore keeps a 1-byte interrupt-mode read pending at all times and moves every byte into
 * a ring buffer; the CLI task reads lines from the ring at its own pace, also while streaming. */
static void CLI_rxTask(void *args)
{
    UART_Transaction trans;
    uint8_t          c;
    uint32_t         next;

    while (1)
    {
        UART_Transaction_init(&trans);
        trans.buf   = &c;
        trans.count = 1U;
        if ((UART_read(gUartHandle[CONFIG_UART0], &trans) == SystemP_SUCCESS) &&
            (trans.status == UART_TRANSFER_STATUS_SUCCESS))
        {
            next = (gCliRxHead + 1U) % CLI_RX_RING_SIZE;
            if (next != gCliRxTail)
            {
                gCliRxRing[gCliRxHead] = c;
                gCliRxHead = next;
                SemaphoreP_post(&gCliRxSem);
            }
            else
            {
                gCliRxOverflow++;
            }
        }
        else
        {
            gCliRxErrors++;                         /* framing / overrun: drop the byte, keep going */
            ClockP_usleep(1000U);
        }
    }
}

static uint8_t CLI_getc(void)
{
    uint8_t c;

    SemaphoreP_pend(&gCliRxSem, SystemP_WAIT_FOREVER);
    c = gCliRxRing[gCliRxTail];
    gCliRxTail = (gCliRxTail + 1U) % CLI_RX_RING_SIZE;
    return c;
}

void Udop_cliInit(void)
{
    int32_t status;

    status  = SemaphoreP_constructCounting(&gCliRxSem, 0U, CLI_RX_RING_SIZE);
    status |= SemaphoreP_constructMutex(&gCliTxLock);
    DebugP_assert(status == SystemP_SUCCESS);
    gCliRxTask = xTaskCreateStatic(CLI_rxTask, "cli_rx", UDOP_CLI_RX_TASK_STACK_WORDS, NULL, UDOP_CLI_RX_TASK_PRI,
                                   gCliRxTaskStack, &gCliRxTaskObj);
    configASSERT(gCliRxTask != NULL);
}

/* Echoes every character like the SDK CLI; line ends on CR or LF */
static int32_t CLI_readLine(char *lineBuf, uint32_t bufSize)
{
    uint8_t  c;
    uint32_t n = 0U;

    while (1)
    {
        c = CLI_getc();
        CLI_putc(c);
        if ((c == '\n') || (c == '\r'))
        {
            lineBuf[n] = '\0';
            CLI_putc('\n');
            return SystemP_SUCCESS;
        }
        if (n < (bufSize - 1U))
        {
            lineBuf[n++] = (char)c;
        }
    }
}

/**************************************************************************
 **************************** Command handlers ****************************
 **************************************************************************/

static int32_t CLI_channelCfg(int32_t argc, char *argv[])
{
    uint32_t i;

    if (argc < 3)
    {
        return -1;
    }
    gUdop.channelCfg.h_RxChCtrlBitMask = (uint16_t)atoi(argv[1]);
    gUdop.channelCfg.h_TxChCtrlBitMask = (uint16_t)atoi(argv[2]);
    gUdop.channelCfg.c_MiscCtrl        = (argc > 3) ? (uint8_t)atoi(argv[3]) : 0U;

    gUdop.numRxAntennas = 0U;
    gUdop.numTxAntennas = 0U;
    for (i = 0U; i < 16U; i++)
    {
        gUdop.numTxAntennas += (uint8_t)((gUdop.channelCfg.h_TxChCtrlBitMask >> i) & 0x1U);
        gUdop.numRxAntennas += (uint8_t)((gUdop.channelCfg.h_RxChCtrlBitMask >> i) & 0x1U);
    }
    if ((gUdop.numRxAntennas > SYS_COMMON_NUM_RX_CHANNEL) || (gUdop.channelCfg.h_TxChCtrlBitMask > 0x3U))
    {
        CLI_write("Error: max 3 RX (mask 7) and 2 TX (mask 3)\r\n");
        return -1;
    }
    return 0;
}

/* <DigOutputSampRate> <DigOutputBitsSel> <DfeFirSel> <NumOfAdcSamples> <ChirpTxMimoPatSel> <ChirpRampEndTime> <ChirpRxHpfSel> */
static int32_t CLI_chirpComnCfg(int32_t argc, char *argv[])
{
    if (argc != 8)
    {
        return -1;
    }
    gUdop.profileComCfg.c_DigOutputSampRate   = (uint8_t)atoi(argv[1]);
    gUdop.profileComCfg.c_DigOutputBitsSel    = (uint8_t)atoi(argv[2]);
    gUdop.profileComCfg.c_DfeFirSel           = (uint8_t)atoi(argv[3]);
    gUdop.profileComCfg.h_NumOfAdcSamples     = (uint16_t)atoi(argv[4]);
    gUdop.profileComCfg.c_ChirpTxMimoPatSel   = (uint8_t)atoi(argv[5]);
    gUdop.profileComCfg.h_ChirpRampEndTime    = (uint16_t)(10.0f * (float)atof(argv[6]));
    gUdop.profileComCfg.c_ChirpRxHpfSel       = (uint8_t)atoi(argv[7]);
    gUdop.profileComCfg.c_VcoMultiChipMode    = 0U;
    gUdop.profileComCfg.c_MiscSettings        = 0U;
    gUdop.profileComCfg.c_HpfFastInitDuration = 15U; /* 1.5 us */

    if ((gUdop.profileComCfg.c_DigOutputSampRate < 8U) || (gUdop.profileComCfg.c_DigOutputSampRate > 100U))
    {
        CLI_write("Error: DigOutputSampRate must be 8..100 (Fs = 100 MHz / value)\r\n");
        return -1;
    }
    if ((gUdop.profileComCfg.h_NumOfAdcSamples < 2U) || (gUdop.profileComCfg.h_NumOfAdcSamples > 2048U))
    {
        CLI_write("Error: NumOfAdcSamples must be 2..2048\r\n");
        return -1;
    }
    gUdop.adcSampRateMHz = UDOP_DIG_SAMP_BASE_MHZ / gUdop.profileComCfg.c_DigOutputSampRate;
    return 0;
}

/* <ChirpIdleTime us> <ChirpAdcSkipSamples> <ChirpTxStartTime us> <ChirpRfFreqSlope MHz/us> <ChirpRfFreqStart GHz> */
static int32_t CLI_chirpTimingCfg(int32_t argc, char *argv[])
{
    if (argc != 6)
    {
        return -1;
    }
    gUdop.profileTimeCfg.h_ChirpIdleTime     = (uint16_t)(10.0f * (float)atof(argv[1]));
    gUdop.profileTimeCfg.h_ChirpAdcStartTime = (uint16_t)(atoi(argv[2]) << 10); /* skip samples */
    gUdop.profileTimeCfg.xh_ChirpTxStartTime = (int16_t)(50.0f * (float)atof(argv[3])); /* 20 ns LSB */
    gUdop.chirpSlope                         = (float)atof(argv[4]);
    gUdop.startFreq                          = (float)atof(argv[5]);

    if ((gUdop.chirpSlope > 399.0f) || (gUdop.chirpSlope < -399.0f))
    {
        CLI_write("Error: |slope| must be <= 399 MHz/us on 60 GHz devices\r\n");
        return -1;
    }
    /* 60 GHz: slope LSB = 3*400*APLL/2^24, start LSB = 3*APLL/2^16 * 2^6 */
    gUdop.profileTimeCfg.xh_ChirpRfFreqSlope = (int16_t)((gUdop.chirpSlope * 1048576.0f) / (3.0f * 100.0f * 100.0f));
    gUdop.profileTimeCfg.w_ChirpRfFreqStart  = (uint32_t)((gUdop.startFreq * 1000.0f * 256.0f) / 300.0f);
    return 0;
}

/* <NumOfChirpsInBurst> <NumOfChirpsAccum> <BurstPeriodicity us> <NumOfBurstsInFrame> <FramePeriodicity ms> <NumOfFrames> */
static int32_t CLI_frameCfg(int32_t argc, char *argv[])
{
    if (argc != 7)
    {
        return -1;
    }
    gUdop.frameCfg.h_NumOfChirpsInBurst = (uint16_t)atoi(argv[1]);
    gUdop.frameCfg.c_NumOfChirpsAccum   = (uint8_t)atoi(argv[2]);
    gUdop.burstPeriodUs                 = (float)atof(argv[3]);
    gUdop.frameCfg.h_NumOfBurstsInFrame = (uint16_t)atoi(argv[4]);
    gUdop.framePeriodMs                 = (float)atof(argv[5]);
    /* The front end always runs infinite frames: a boundary stop issued on an idle frame
     * timer stays latched and ends the next run after one frame. NumOfFrames is enforced
     * in software instead (stop is issued while frames are still running). */
    gUdop.numFramesReq                  = (uint32_t)atoi(argv[6]);
    gUdop.frameCfg.h_NumOfFrames        = 0U;

    gUdop.frameCfg.w_BurstPeriodicity = (uint32_t)(10.0f * gUdop.burstPeriodUs);
    gUdop.frameCfg.w_FramePeriodicity = (uint32_t)((gUdop.framePeriodMs * UDOP_XTAL_HZ) / 1000.0f);
    return 0;
}

/* <save> <restore> <rxGain dB> <txBackoff dB> <flashOffset> */
static int32_t CLI_factoryCalibCfg(int32_t argc, char *argv[])
{
    uint32_t rxGain, backoff;

    if (argc != 6)
    {
        return -1;
    }
    if ((atoi(argv[1]) != 0) || (atoi(argv[2]) != 0))
    {
        CLI_write("Note: flash save/restore is not built in; calibration runs at every sensorStart\r\n");
    }
    rxGain  = (uint32_t)atoi(argv[3]);
    backoff = (uint32_t)atoi(argv[4]);
    if ((rxGain < 30U) || (rxGain > 40U))
    {
        CLI_write("Error: rxGain must be 30..40 dB\r\n");
        return -1;
    }
    if (backoff > 26U)
    {
        CLI_write("Error: txBackoff must be 0..26 dB\r\n");
        return -1;
    }
    gUdop.factoryCal.rxGain       = (uint8_t)rxGain;
    gUdop.factoryCal.txBackoffSel = (uint8_t)(2U * backoff); /* 0.5 dB units */
    return 0;
}

static int32_t CLI_adcLogging(int32_t argc, char *argv[])
{
    if (argc < 2)
    {
        return -1;
    }
    gUdop.adcLoggingMode = (uint8_t)atoi(argv[1]);
    if (gUdop.adcLoggingMode != 2U)
    {
        CLI_write("Note: this firmware always streams the micro-Doppler over SPI\r\n");
    }
    return 0;
}

static int32_t CLI_lowPowerCfg(int32_t argc, char *argv[])
{
    if (argc != 2)
    {
        return -1;
    }
    gUdop.lowPowerMode = (uint8_t)atoi(argv[1]);
    if (gUdop.lowPowerMode != 0U)
    {
        CLI_write("Note: low power mode is not supported while streaming, ignored\r\n");
    }
    return 0;
}

/* <FrameTrigMode> <LoopBackEn> <FrameLivMonEn> <FrameTrigTimerVal> */
static int32_t CLI_sensorStart(int32_t argc, char *argv[])
{
    if ((argc != 1) && (argc != 5))
    {
        return -1;
    }
    memset((void *)&gUdop.startCfg, 0, sizeof(gUdop.startCfg));
    if (argc == 5)
    {
        gUdop.startCfg.frameTrigMode     = (uint8_t)atoi(argv[1]);
        gUdop.startCfg.chirpStartSigLbEn = (uint8_t)atoi(argv[2]);
        gUdop.startCfg.frameLivMonEn     = (uint8_t)atoi(argv[3]);
        gUdop.startCfg.frameTrigTimerVal = (uint8_t)atoi(argv[4]);
    }
    if (gUdop.startCfg.frameLivMonEn != 0U)
    {
        CLI_write("Note: live monitors are not built in, FrameLivMonEn forced to 0\r\n");
        gUdop.startCfg.frameLivMonEn = 0U;
    }
    return Udop_sensorStart();
}

static int32_t CLI_sensorStop(int32_t argc, char *argv[])
{
    return Udop_sensorStop();
}

static int32_t CLI_version(int32_t argc, char *argv[])
{
    T_RL_API_DFP_FW_VER_GET_RSP ver;

    CLI_write("Platform                : %s\r\n", (gUdop.isDevAOP != 0U) ? "XWRL6432AOP" : "XWRL6432");
    memset((void *)&ver, 0, sizeof(ver));
    if (gUdop.ctrlHandle == NULL)
    {
        CLI_write("mmWave front end       : NOT initialized (sensorStart unavailable, udopSelfTest works)\r\n");
    }
    else if (rl_mmWaveDfpVerGet(M_DFP_DEVICE_INDEX_0, &ver) == M_DFP_RET_CODE_OK)
    {
        CLI_write("RFS Firmware Version    : %02d.%02d.%02d.%02d\r\n", ver.z_RfsRomVersion.c_GenVerNum,
                  ver.z_RfsRomVersion.c_MajorVerNum, ver.z_RfsRomVersion.c_MinorVerNum, ver.z_RfsRomVersion.c_BuildVerNum);
        CLI_write("RFS Patch Version       : %02d.%02d.%02d.%02d\r\n", ver.z_RfsPatchVersion.c_GenVerNum,
                  ver.z_RfsPatchVersion.c_MajorVerNum, ver.z_RfsPatchVersion.c_MinorVerNum, ver.z_RfsPatchVersion.c_BuildVerNum);
        CLI_write("mmWaveLink Version      : %02d.%02d.%02d.%02d\r\n", ver.z_MmwlLibVersion.c_GenVerNum,
                  ver.z_MmwlLibVersion.c_MajorVerNum, ver.z_MmwlLibVersion.c_MinorVerNum, ver.z_MmwlLibVersion.c_BuildVerNum);
    }
    CLI_write("mmWave SDK Version      : %s\r\n", SDK_VERSION_STRING);
    CLI_write("Micro-Doppler (HWA 1.2) : packet v%u, ADC buffer %u B\r\n", UDOP_PKT_VERSION, UDOP_FRAME_BUF_BYTES);
    return 0;
}

static const char * const gOutName[5] = { "uDoppler", "uDoppler+RD map", "uDoppler+complex bin", "uDoppler+RD map+complex bin",
                                          "complex bin only" };

/* Range bins of the current profile (0 before the first chirpComnCfg) */
static uint32_t CLI_numRangeBins(void)
{
    return (uint32_t)gUdop.profileComCfg.h_NumOfAdcSamples / 2U;
}

static int32_t CLI_setRangeBin(long bin, int32_t argc, char *argv[], int32_t hwArg)
{
    Udop_Cfg cfg;
    long     hw;
    uint32_t nRange = (gUdop.sensorStarted != 0U) ? gUdop.geom.numRangeBins : CLI_numRangeBins();

    Udop_cfgGet(&cfg);
    hw = (argc > hwArg) ? strtol(argv[hwArg], NULL, 0) : (long)cfg.halfWidth;
    if ((bin < 0) || ((nRange != 0U) && ((uint32_t)bin >= nRange)))
    {
        CLI_write("Error: range bin must be 0..%u\r\n", (nRange != 0U) ? (nRange - 1U) : 0U);
        return -1;
    }
    if ((hw < 0) || (hw > 16))
    {
        CLI_write("Error: halfWidth must be 0..16 bins\r\n");
        return -1;
    }
    cfg.rangeBin    = (uint16_t)bin;
    cfg.halfWidth   = (uint16_t)hw;
    cfg.rangeBinSet = 1U;
    cfg.trackEnable = 0U;                           /* a manual choice stops the tracking */
    Udop_cfgSet(&cfg);
    if (gUdop.sensorStarted != 0U)
    {
        CLI_write("micro-Doppler from range bins %ld..%ld (%.3f m)\r\n", (bin > hw) ? (bin - hw) : 0L,
                  ((uint32_t)(bin + hw) < nRange) ? (bin + hw) : (long)(nRange - 1U),
                  (double)(bin * gUdop.geom.rangeResM));
    }
    return 0;
}

/* <rangeBin -1=0.5m> <halfWidth> <vaMask> <clutterRemoval 0/1> <outputMode 0..4> */
static int32_t CLI_udopCfg(int32_t argc, char *argv[])
{
    Udop_Cfg cfg;
    long     bin, hw, mask, clutter, out;

    if (argc != 6)
    {
        return -1;
    }
    bin     = strtol(argv[1], NULL, 0);
    hw      = strtol(argv[2], NULL, 0);
    mask    = strtol(argv[3], NULL, 0);
    clutter = strtol(argv[4], NULL, 0);
    out     = strtol(argv[5], NULL, 0);
    Udop_cfgGet(&cfg);

    if ((mask <= 0) || (mask > 0x3F))
    {
        CLI_write("Error: vaMask must be 0x01..0x3F (bit v = TX v/numRx, RX v%%numRx)\r\n");
        return -1;
    }
    if (((clutter != 0) && (clutter != 1)) || (out < 0) || (out > 4))
    {
        CLI_write("Error: clutterRemoval must be 0/1, outputMode 0..4 (0 column, 1 +map, 2 +complex bin, 3 all, 4 complex bin only)\r\n");
        return -1;
    }
    if ((gUdop.sensorStarted != 0U) && ((uint8_t)out != cfg.outputMode))
    {
        CLI_write("Error: outputMode changes the SPI packet size, issue sensorStop first\r\n");
        return -1;
    }
    if ((gUdop.sensorStarted != 0U) && ((mask & ((1L << gUdop.geom.numVa) - 1L)) == 0))
    {
        CLI_write("Error: vaMask selects none of the %u virtual antennas\r\n", gUdop.geom.numVa);
        return -1;
    }
    if (bin >= 0)
    {
        if (CLI_setRangeBin(bin, argc, argv, 2) != 0)
        {
            return -1;
        }
        Udop_cfgGet(&cfg);
    }
    else
    {
        cfg.rangeBinSet = 0U;                       /* 0.5 m at sensorStart */
        cfg.halfWidth   = (uint16_t)((hw < 0) ? 0 : ((hw > 16) ? 16 : hw));
    }
    cfg.vaMask         = (uint16_t)mask;
    cfg.clutterRemoval = (uint8_t)clutter;
    cfg.outputMode     = (uint8_t)out;
    Udop_cfgSet(&cfg);
    return 0;
}

/* <bin> [halfWidth] */
static int32_t CLI_udopRangeBin(int32_t argc, char *argv[])
{
    if ((argc != 2) && (argc != 3))
    {
        return -1;
    }
    return CLI_setRangeBin(strtol(argv[1], NULL, 0), argc, argv, 2);
}

/* <metres> [halfWidth] */
static int32_t CLI_udopRange(int32_t argc, char *argv[])
{
    float res = (gUdop.sensorStarted != 0U) ? gUdop.geom.rangeResM : Udop_rangeResM();
    float m;

    if ((argc != 2) && (argc != 3))
    {
        return -1;
    }
    if (res <= 0.0f)
    {
        CLI_write("Error: configure the chirp profile first (chirpComnCfg, chirpTimingCfg)\r\n");
        return -1;
    }
    m = (float)atof(argv[1]);
    return CLI_setRangeBin((long)floorf((m / res) + 0.5f), argc, argv, 2);
}

/* <0|1> [minRange m] */
static int32_t CLI_udopTrack(int32_t argc, char *argv[])
{
    Udop_Cfg cfg;
    float    minM;

    if ((argc != 2) && (argc != 3))
    {
        return -1;
    }
    Udop_cfgGet(&cfg);
    minM = (argc == 3) ? (float)atof(argv[2]) : cfg.trackMinM;
    if ((minM < 0.0f) || (minM > 100.0f))
    {
        CLI_write("Error: minRange must be 0..100 m\r\n");
        return -1;
    }
    cfg.trackEnable = (uint8_t)(atoi(argv[1]) != 0);
    cfg.trackMinM   = minM;
    Udop_cfgSet(&cfg);
    return 0;
}

/* [range m] [velocity m/s] [printColumn 0/1]: synthetic frame through the real HWA chain (sensor stopped) */
static int32_t CLI_udopSelfTest(int32_t argc, char *argv[])
{
    float   rangeM = (argc > 1) ? (float)atof(argv[1]) : 0.6f;
    float   velMps = (argc > 2) ? (float)atof(argv[2]) : 1.0f;
    uint8_t print  = (argc > 3) ? (uint8_t)(atoi(argv[3]) != 0) : 1U;

    if (gUdop.sensorStarted != 0U)
    {
        CLI_write("Error: issue sensorStop first (the self-test uses the ADC frame buffer and the HWA)\r\n");
        return -1;
    }
    if ((gUdop.profileComCfg.h_NumOfAdcSamples == 0U) || (gUdop.numRxAntennas == 0U) ||
        (gUdop.frameCfg.h_NumOfBurstsInFrame == 0U) || (gUdop.chirpSlope == 0.0f))
    {
        CLI_write("Error: send the chirp profile first (channelCfg, chirpComnCfg, chirpTimingCfg, frameCfg)\r\n");
        return -1;
    }
    Udop_captureGeometry();
    if (gUdop.bytesPerFrame > UDOP_FRAME_BUF_BYTES)
    {
        CLI_write("Error: ADC frame is %u bytes, buffer is %u bytes\r\n", gUdop.bytesPerFrame, UDOP_FRAME_BUF_BYTES);
        return -1;
    }
    if (Udop_hwaConfig() != 0)
    {
        return -1;
    }
    return Udop_selfTest(rangeM, velMps, print);
}

static int32_t CLI_udopStatus(int32_t argc, char *argv[])
{
    const Udop_Geom  *g  = &gUdop.geom;
    const Udop_Stats *st = &gUdop.stats;
    Udop_Cfg          cfg;
    uint32_t          vaMask, i, nva = 0U;

    Udop_cfgGet(&cfg);
    vaMask = cfg.vaMask & ((g->numVa != 0U) ? ((1UL << g->numVa) - 1U) : 0x3FU);
    for (i = 0U; i < 6U; i++)
    {
        nva += (vaMask >> i) & 1U;
    }
    CLI_write("Selection   : range bin %u +/- %u%s, tracking %s (min %.2f m), VA mask 0x%02x (%u VA), clutter removal %s, output %s\r\n",
              cfg.rangeBin, cfg.halfWidth, (cfg.rangeBinSet != 0U) ? "" : " (default 0.5 m)",
              (cfg.trackEnable != 0U) ? "on" : "off", (double)cfg.trackMinM, vaMask, nva,
              (cfg.clutterRemoval != 0U) ? "on" : "off", gOutName[(cfg.outputMode <= 4U) ? cfg.outputMode : 0U]);
    if (gUdop.sensorStarted != 0U)
    {
        CLI_write("Last column : bins %u..%u (%.3f..%.3f m), peak %+.2f m/s (%.1f dB), centroid %+.2f m/s\r\n",
                  st->lastBinLo, st->lastBinHi, (double)(st->lastBinLo * g->rangeResM), (double)(st->lastBinHi * g->rangeResM),
                  (double)st->lastPeakVelMps, (double)st->lastPeakPowDb, (double)st->lastCentroidMps);
        CLI_write("Timing      : processing %u us (max %u us), of which HWA %u us\r\n",
                  st->procTimeUs, st->procTimeMaxUs, st->hwaTimeUs);
    }
    CLI_write("Counters    : started %u, frameStarts %u, captured %u, processed %u, sent %u, overrun %u, dropped %u, "
              "spiErr %u, hwaErr %u, dmaErr %u\r\n",
              gUdop.sensorStarted, gUdop.frameStartCnt, gUdop.framesCaptured, gUdop.framesProcessed, gUdop.framesSent,
              gUdop.overrunCnt, gUdop.droppedCnt, gUdop.spiErrCnt, st->hwaErrCnt, st->dmaErrCnt);
    CLI_write("UART RX     : overflow %u, errors %u\r\n", gCliRxOverflow, gCliRxErrors);
    if (gUdop.sensorStarted != 0U)
    {
        Udop_printSummary();
    }
    return 0;
}

/* Front-end frame timer + stream hardware state (bring-up / debug) */
static int32_t CLI_dbg(int32_t argc, char *argv[])
{
    T_RL_API_SENSOR_STATUS_RSP st;
    volatile uint32_t *tpcc  = (volatile uint32_t *)CSL_APP_TPCC_A_U_BASE;
    volatile uint32_t *tpccB = (volatile uint32_t *)CSL_APP_TPCC_B_U_BASE;
    volatile uint32_t *p37   = (volatile uint32_t *)(CSL_APP_TPCC_B_U_BASE + 0x4000U + (1U * 32U));
    volatile uint32_t *mcspi = (volatile uint32_t *)CSL_MCU_MCSPI0_CFG_BASE;
    int32_t ret;

    memset((void *)&st, 0, sizeof(st));
    ret = rl_sensStatusGet(M_DFP_DEVICE_INDEX_0, &st);
    CLI_write("FT: ret %d frame %u burst %u chirp %u framePeriodTmr %u startStop 0x%x\r\n", ret, st.h_FrameCount,
              st.h_BurstCount, st.w_ChirpCount, st.w_FramePeriodTimerVal, st.c_FrameStartStopStatus);
    CLI_write("SW: started %u frameStarts %u captured %u processed %u sent %u overrun %u dropped %u spiErr %u busy %u/%u/%u\r\n",
              gUdop.sensorStarted, gUdop.frameStartCnt, gUdop.framesCaptured, gUdop.framesProcessed, gUdop.framesSent,
              gUdop.overrunCnt, gUdop.droppedCnt, gUdop.spiErrCnt, gUdop.busy, gUdop.procBusy, gUdop.spiBusy);
    /* Chirp copy: TPCC_B ch/tcc 1. ER 0x1000, EER 0x1020, EMR 0x300, IPR 0x1068 */
    CLI_write("EDMA-B chirp ch1: ER %u EER %u EMR %u IPR %u | PaRAM aCnt %u bCnt %u dst 0x%08x link 0x%04x\r\n",
              (tpccB[0x1000U / 4U] >> 1) & 1U, (tpccB[0x1020U / 4U] >> 1) & 1U, (tpccB[0x300U / 4U] >> 1) & 1U,
              (tpccB[0x1068U / 4U] >> 1) & 1U, p37[2] & 0xFFFFU, p37[2] >> 16, p37[3], p37[5] & 0xFFFFU);
    CLI_write("EDMA CCERR 0x%x EMR 0x%08x | MCSPI CH0CONF 0x%08x CH0STAT 0x%08x CH0CTRL 0x%08x IRQSTATUS 0x%08x\r\n",
              tpcc[0x318U / 4U], tpcc[0x300U / 4U], mcspi[0x12CU / 4U], mcspi[0x130U / 4U], mcspi[0x134U / 4U],
              mcspi[0x118U / 4U]);
    /* MCSPI RX/TX DMA channels 0/1: ER 0x1000, EER 0x1020, SER 0x1038, IPR 0x1068, IER 0x1050, DCHMAP 0x100 */
    CLI_write("EDMA ch0/1: ER 0x%x EER 0x%x SER 0x%x IPR 0x%08x IER 0x%08x QSTAT0 0x%08x\r\n",
              tpcc[0x1000U / 4U] & 3U, tpcc[0x1020U / 4U] & 3U, tpcc[0x1038U / 4U] & 3U, tpcc[0x1068U / 4U],
              tpcc[0x1050U / 4U], tpcc[0x600U / 4U]);
    {
        uint32_t ch;
        for (ch = 0U; ch < 2U; ch++)
        {
            uint32_t pid = (tpcc[(0x100U / 4U) + ch] >> 5) & 0x1FFU;
            volatile uint32_t *pp = (volatile uint32_t *)(CSL_APP_TPCC_A_U_BASE + 0x4000U + (pid * 32U));
            CLI_write("  ch%u -> PaRAM %u: opt 0x%08x src 0x%08x aCnt %u bCnt %u dst 0x%08x bidx 0x%08x link 0x%04x\r\n",
                      ch, pid, pp[0], pp[1], pp[2] & 0xFFFFU, pp[2] >> 16, pp[3], pp[4], pp[5] & 0xFFFFU);
        }
    }
    return 0;
}

static int32_t CLI_baudRate(int32_t argc, char *argv[])
{
    CLI_write("Error: CLI baud rate is fixed at 115200 in this firmware\r\n");
    return -1;
}

/* Processing-chain commands of the SDK/Toolbox demos: accepted, no effect */
static int32_t CLI_ignored(int32_t argc, char *argv[])
{
    return 0;
}

/* latency [reset]: min / mean / max of every stage since power-up or the last "latency reset" */
static int32_t CLI_latency(int32_t argc, char *argv[])
{
    static const char * const names[DIAG_LAT_COUNT] =
    {
        "ADC -> HWA M0 (EDMA)", "range FFT (HWA)", "clutter removal", "Doppler FFT + |.| (HWA)",
        "HWA M2/M3 -> RAM", "antenna sum", "column + bin pick", "FRAME TOTAL", "  of which HWA busy",
        "frame ISR -> processing",
        "window -> task start", "noise gate + scale", "quantize", "ENCODER (int8 network)", "gate..match total",
        "last chirp -> match",
        "cosine match (bank)", "(unused)"
    };
    static Diag_Lat lat[DIAG_LAT_COUNT];
    uint32_t        i;

    if ((argc > 1) && (strcmp(argv[1], "reset") == 0))
    {
        Diag_latReset();
        CLI_write("latency: statistics cleared\r\n");
        return 0;
    }
    Diag_latGet(lat);
    CLI_write("LATENCY %-26s %7s %9s %9s %9s %9s (us)\r\n", "stage", "n", "min", "mean", "max", "last");
    for (i = 0U; i < (uint32_t)DIAG_LAT_COUNT; i++)
    {
        if ((i == (uint32_t)DIAG_LAT_ADC_DMA) || (i == (uint32_t)DIAG_LAT_WAIT) || (i == (uint32_t)DIAG_LAT_MATCH))
        {
            CLI_write("LATENCY -- %s\r\n", (i == (uint32_t)DIAG_LAT_ADC_DMA) ? "radar chain, per frame (all RX)" :
                      (i == (uint32_t)DIAG_LAT_WAIT) ? "M1 matcher, per window" : "M1 matcher, label bank");
        }
        if (lat[i].n == 0U)
        {
            CLI_write("LATENCY %-26s %7u %9s %9s %9s %9s\r\n", names[i], 0U, "-", "-", "-", "-");
        }
        else
        {
            CLI_write("LATENCY %-26s %7u %9u %9u %9u %9u\r\n", names[i], lat[i].n, lat[i].minUs,
                      (uint32_t)(lat[i].sumUs / lat[i].n), lat[i].maxUs, lat[i].lastUs);
        }
    }
    return 0;
}

static int32_t CLI_help(int32_t argc, char *argv[]);

static const CLI_CmdEntry gCliCmds[] =
{
    { "sensorStop",     "<FrameStopMode>",                                                              CLI_sensorStop      },
    { "channelCfg",     "<RxChCtrlBitMask> <TxChCtrlBitMask> <MiscCtrl>",                               CLI_channelCfg      },
    { "chirpComnCfg",   "<DigOutputSampRate> <DigOutputBitsSel> <DfeFirSel> <NumOfAdcSamples> <ChirpTxMimoPatSel 0/1=TDM/4=BPM> <ChirpRampEndTime us> <ChirpRxHpfSel>", CLI_chirpComnCfg },
    { "chirpTimingCfg", "<ChirpIdleTime us> <ChirpAdcSkipSamples> <ChirpTxStartTime us> <ChirpRfFreqSlope MHz/us> <ChirpRfFreqStart GHz>", CLI_chirpTimingCfg },
    { "frameCfg",       "<NumOfChirpsInBurst> <NumOfChirpsAccum> <BurstPeriodicity us> <NumOfBurstsInFrame> <FramePeriodicity ms> <NumOfFrames 0=inf>", CLI_frameCfg },
    { "factoryCalibCfg","<save> <restore> <rxGain dB> <txBackoff dB> <flashOffset>",                    CLI_factoryCalibCfg },
    { "adcLogging",     "<2 = SPI> (accepted, the micro-Doppler always goes out over SPI)",             CLI_adcLogging      },
    { "lowPowerCfg",    "<0>",                                                                          CLI_lowPowerCfg     },
    { "sensorStart",    "<FrameTrigMode> <LoopBackEn> <FrameLivMonEn> <FrameTrigTimerVal>",             CLI_sensorStart     },
    { "version",        "",                                                                             CLI_version         },
    { "udopCfg",        "<rangeBin -1=0.5m> <halfWidth> <vaMask 0x3F=all> <clutterRemoval 0/1> <outputMode 0=uDoppler 1=+map 2=+complex bin 3=all 4=complex bin only>", CLI_udopCfg },
    { "udopRangeBin",   "<bin> [halfWidth]   live: range bin of the range-Doppler map to take the micro-Doppler from", CLI_udopRangeBin },
    { "udopRange",      "<metres> [halfWidth]   live: same, by distance",                                CLI_udopRange       },
    { "udopTrack",      "<0|1> [minRange m]   live: follow the strongest moving target",                 CLI_udopTrack       },
    { "udopStatus",     "selection, last micro-Doppler column, processing time, counters",              CLI_udopStatus      },
    { "udopSelfTest",   "[range m] [velocity m/s] [printColumn]   synthetic frame through the HWA chain (no RF)", CLI_udopSelfTest },
    { "m1Cfg",          "<enable 0/1> <hop 1..20 frames> <noiseGate dB, 10, -1 = off> <print 0=off 1=all 2=top 3=on change>   live: M1 radar-text matcher", M1_cliCfg },
    { "m1Status",       "M1 matcher: last match, timing, counters, memory",                             M1_cliStatus        },
    { "m1Bench",        "[runs 1..200]   time gate / quantize / int8 encoder / match on the newest window (wall-clock us)", M1_cliBench },
    { "m1SelfTest",     "int8 encoder on the built-in test vectors, bit-exact against the PC simulator", M1_cliSelfTest     },
    { "m1Label",        "<idx> <name> <scale> <128 hex chars>   set a label from an offline text embedding (host/m1_label.py)", M1_cliLabel },
    { "m1LabelDel",     "<idx>   remove a label from the bank",                                           M1_cliLabelDel      },
    { "m1Bank",         "list the labels of the bank",                                                    M1_cliBank          },
    { "m1Energy",       "<ms> <mode 0=as is 1=busy 2=infer 3=net>   INA228 charge/energy over a run (host/m1_measure.py)", M1_cliEnergy },
    { "inaStatus",      "[init]   current and VBUS of the INA228 rails",                                  M1_cliIna           },
    { "udopUart",       "<N>   live: micro-Doppler column on the UART every N frames (UDOP lines, visualizer), 0 = off", M1_cliUart },
    { "udopSpi",        "<0|1>   live: also send the packet over SPI (needs an SPI host reading it)",    M1_cliSpi           },
    { "latency",        "[reset]   min / mean / max time of every stage: HWA FFTs, network inference, training", CLI_latency },
    { "dbg",            "front-end frame timer, EDMA and MCSPI state",                                  CLI_dbg             },
    { "rawAdcStatus",   NULL,                                                                           CLI_udopStatus      },
    { "baudRate",       "(not supported)",                                                              CLI_baudRate        },
    { "help",           "",                                                                             CLI_help            },
    /* accepted and ignored */
    { "guiMonitor",                     NULL, CLI_ignored },
    { "sigProcChainCfg",                NULL, CLI_ignored },
    { "cfarCfg",                        NULL, CLI_ignored },
    { "cfarScndPassCfg",                NULL, CLI_ignored },
    { "aoaFovCfg",                      NULL, CLI_ignored },
    { "rangeSelCfg",                    NULL, CLI_ignored },
    { "clutterRemoval",                 NULL, CLI_ignored },
    { "compRangeBiasAndRxChanPhase",    NULL, CLI_ignored },
    { "measureRangeBiasAndRxChanPhase", NULL, CLI_ignored },
    { "antGeometryCfg",                 NULL, CLI_ignored },
    { "sensorPosition",                 NULL, CLI_ignored },
    { "adcDataSource",                  NULL, CLI_ignored },
    { "compressionCfg",                 NULL, CLI_ignored },
    { "minorStateCfg",                  NULL, CLI_ignored },
    { "majorStateCfg",                  NULL, CLI_ignored },
    { "clusterCfg",                     NULL, CLI_ignored },
    { "mpdBoundaryBox",                 NULL, CLI_ignored },
    { "boundaryBox",                    NULL, CLI_ignored },
    { "presenceBoundaryBox",            NULL, CLI_ignored },
    { "stateParam",                     NULL, CLI_ignored },
    { "gatingParam",                    NULL, CLI_ignored },
    { "allocationParam",                NULL, CLI_ignored },
    { "maxAcceleration",                NULL, CLI_ignored },
    { "trackingCfg",                    NULL, CLI_ignored },
    { "microDopplerCfg",                NULL, CLI_ignored },
    { "classifierCfg",                  NULL, CLI_ignored },
};

#define CLI_NUM_CMDS    (sizeof(gCliCmds) / sizeof(gCliCmds[0]))

static int32_t CLI_help(int32_t argc, char *argv[])
{
    uint32_t i;

    for (i = 0U; i < CLI_NUM_CMDS; i++)
    {
        if (gCliCmds[i].help != NULL)
        {
            CLI_write("%-16s %s\r\n", gCliCmds[i].cmd, gCliCmds[i].help);
        }
    }
    CLI_write("Processing-chain commands of the SDK demos are accepted and ignored.\r\n");
    return 0;
}

/**************************************************************************
 ******************************* CLI loop *********************************
 **************************************************************************/

int32_t Udop_cliExecuteLine(char *line)
{
    char    *argv[CLI_MAX_ARGS];
    int32_t  argc = 0;
    int32_t  status;
    uint32_t i;
    char    *tok;

    if ((line[0] == '%') || (line[1] == '%'))
    {
        CLI_write("Skipped\n");
        return 0;
    }

    tok = strtok(line, " \t\r\n");
    while ((tok != NULL) && (argc < (int32_t)CLI_MAX_ARGS))
    {
        argv[argc++] = tok;
        tok = strtok(NULL, " \t\r\n");
    }
    if (argc == 0)
    {
        return 0;
    }

    for (i = 0U; i < CLI_NUM_CMDS; i++)
    {
        if (strcmp(gCliCmds[i].cmd, argv[0]) == 0)
        {
            status = gCliCmds[i].fxn(argc, argv);
            if (status == 0)
            {
                CLI_write("Done\r\n\n");
            }
            else
            {
                CLI_write("Error %d\r\n", status);
            }
            return status;
        }
    }
    CLI_write("'%s' is not recognized as a CLI command\r\n", argv[0]);
    return -1;
}

#define GEST_STR2(x) #x
#define GEST_STR(x)  GEST_STR2(x)

#if (UDOP_AUTOSTART != 0U) || (UDOP_BOOT_SELFTEST != 0U)
/* Built-in 0..1 m, 64 samples, 64 loops, 2TX TDM, 3RX, 20 fps profile + M1 matcher (profiles/m1_0_1m_tdm_20fps.cfg) */
static const char * const gBuiltinCfg[] =
{
    "sensorStop 0",
    "channelCfg 7 3 0",
    "chirpComnCfg 20 0 0 64 1 15.5 1",
    "chirpTimingCfg 10 10 0 250 59.5",
    "frameCfg 2 0 200 64 50 0",
    "factoryCalibCfg 0 0 30 10 0x1ff000",
    "adcLogging 2",
    "lowPowerCfg 0",
    "udopCfg " GEST_STR(GEST_RANGE_BIN_CFG) " 0 0x3F 1 4",     /* model's range bin, complex bin only */
    "m1Cfg 1 " GEST_STR(GEST_HOP_CFG) " " GEST_STR(GEST_GATE_DB_CFG) " 1",     /* matcher on, full M1 lines */
    "udopSpi 0",                    /* no SPI host needed */
#if (UDOP_BOOT_SELFTEST != 0U)
    "udopRangeBin 13 1",
    "udopSelfTest 0.6 1.0 1",       /* HWA chain on a synthetic frame: needs no RF and no UART input */
    "udopSelfTest 0.75 -2.3 0",
    "udopRangeBin " GEST_STR(GEST_RANGE_BIN_CFG) " 0",
#endif
#if (UDOP_AUTOSTART != 0U)
    "sensorStart 0 0 0 0",
#endif
};
#endif

void Udop_cliRun(void)
{
    char line[CLI_LINE_BUF_SIZE];

    CLI_write("******************************************************\r\n"
              "IWRL6432AOP micro-Doppler (HWA 1.2) + int8 gesture CNN (SDK %s)\r\n"
              "******************************************************\r\n", SDK_VERSION_STRING);
    M1_printInfo();

#if (UDOP_BOOT_SELFTEST != 0U)
    {
        float f = 1.5f;
        CLI_write("printf check: %d %.3f %e (expect 7 1.500 1.234568e+04)\r\n", 7, (double)f, 12345.678);
    }
#endif
#if (UDOP_AUTOSTART != 0U) || (UDOP_BOOT_SELFTEST != 0U)
    {
        uint32_t i;
        for (i = 0U; i < (sizeof(gBuiltinCfg) / sizeof(gBuiltinCfg[0])); i++)
        {
            strncpy(line, gBuiltinCfg[i], sizeof(line) - 1U);
            line[sizeof(line) - 1U] = '\0';
            CLI_write("%s\r\n", line);
            (void)Udop_cliExecuteLine(line);
        }
    }
#endif

    while (1)
    {
        CLI_write(CLI_PROMPT);
        memset((void *)line, 0, sizeof(line));
        (void)CLI_readLine(line, sizeof(line));     /* receive errors are counted by CLI_rxTask */
        (void)Udop_cliExecuteLine(line);
    }
}
