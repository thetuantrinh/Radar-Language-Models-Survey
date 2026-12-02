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

/* mmWave front-end control: init, factory calibration, profile/chirp/frame
 * configuration, ADC buffer setup, start and stop (same as the raw ADC SPI streamer;
 * sensorStart also programs the HWA chain, see Udop_hwaConfig()). */

#include <stdint.h>
#include <string.h>
#include <math.h>

#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/SemaphoreP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/AddrTranslateP.h>
#include <drivers/gpio.h>
#include <drivers/soc.h>
#include <drivers/hw_include/cslr_adcbuf.h>
#include <common/syscommon.h>

#include "FreeRTOS.h"
#include "task.h"

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"

#include "udop.h"
#include "m1.h"
#include "diag.h"

/* Device RF trim check (same meaning as factory_cal.h in the SDK demo) */
#define UDOP_RF_SYNTH_TRIM_VALID     (1U)

/* Per-chirp parameter LUT in FECSS memory (per-chirp control is disabled, the
 * LUT addresses are only required by the MMWave_addChirp API). */
typedef struct
{
    uint32_t StartFreqHighRes[4];
    uint32_t StartFreqLowRes[4];
    int16_t  ChirpSlope[4];
    uint16_t ChirpIdleTime[4];
    uint16_t ChirpAdcStartTime[4];
    int16_t  ChirpTxStartTime[4];
    uint8_t  ChirpTxEn[4];
    uint8_t  ChirpBpmEn[4];
} Udop_PerChirpLut;

static Udop_PerChirpLut * const gPerChirpLut = (Udop_PerChirpLut *)(0x21880000U);

Udop_MCB gUdop = {0};

/**************************************************************************
 ************************** ADC buffer setup ******************************
 **************************************************************************/

static void Udop_adcBufConfig(uint16_t rxChannelEn, uint32_t chanDataSize)
{
    CSL_app_hwa_adcbuf_ctrlRegs *regs = (CSL_app_hwa_adcbuf_ctrlRegs *)CSL_APP_HWA_ADCBUF_CTRL_U_BASE;
    uint16_t offset = 0U;
    uint32_t chanDataSizeAligned16 = ((chanDataSize + 15U) / 16U) * 16U;
    uint8_t  channel;

    CSL_FINS(regs->ADCBUFCFG1, APP_HWA_ADCBUF_CTRL_ADCBUFCFG1_ADCBUFCFG1_RX0EN, 0);
    CSL_FINS(regs->ADCBUFCFG1, APP_HWA_ADCBUF_CTRL_ADCBUFCFG1_ADCBUFCFG1_RX1EN, 0);
    CSL_FINS(regs->ADCBUFCFG1, APP_HWA_ADCBUF_CTRL_ADCBUFCFG1_ADCBUFCFG1_RX2EN, 0);

    /* Enabled RX channels are packed back to back: RX0[N], RX1[N], RX2[N] */
    for (channel = 0U; channel < SYS_COMMON_NUM_RX_CHANNEL; channel++)
    {
        if ((rxChannelEn & (0x1U << channel)) == 0U)
        {
            continue;
        }
        switch (channel)
        {
            case 0U:
                CSL_FINS(regs->ADCBUFCFG1, APP_HWA_ADCBUF_CTRL_ADCBUFCFG1_ADCBUFCFG1_RX0EN, 1);
                CSL_FINS(regs->ADCBUFCFG2, APP_HWA_ADCBUF_CTRL_ADCBUFCFG2_ADCBUFCFG2_ADCBUFADDRX0, (offset >> 4));
                break;
            case 1U:
                CSL_FINS(regs->ADCBUFCFG1, APP_HWA_ADCBUF_CTRL_ADCBUFCFG1_ADCBUFCFG1_RX1EN, 1);
                CSL_FINS(regs->ADCBUFCFG2, APP_HWA_ADCBUF_CTRL_ADCBUFCFG2_ADCBUFCFG2_ADCBUFADDRX1, (offset >> 4));
                break;
            default:
                CSL_FINS(regs->ADCBUFCFG1, APP_HWA_ADCBUF_CTRL_ADCBUFCFG1_ADCBUFCFG1_RX2EN, 1);
                CSL_FINS(regs->ADCBUFCFG3, APP_HWA_ADCBUF_CTRL_ADCBUFCFG3_ADCBUFCFG3_ADCBUFADDRX2, (offset >> 4));
                break;
        }
        offset += (uint16_t)chanDataSizeAligned16;
    }
}

/**************************************************************************
 ************************ mmWave configuration ****************************
 **************************************************************************/

static void Udop_populateOpenCfg(MMWave_OpenCfg *openCfg)
{
    memset((void *)openCfg, 0, sizeof(MMWave_OpenCfg));
    openCfg->useRunTimeCalib             = true;
    openCfg->runTxCLPCCalib              = false;
    openCfg->ptrfecTxclpcCalCmd          = &gUdop.txClpcCalCmd;
    openCfg->useCustomCalibration        = false;
    openCfg->customCalibrationEnableMask = 0U;
    /* No DCA1000/RDIF: the data leaves over SPI */
    openCfg->fecRDIFCtrlCmd.c_RdifEnable      = M_RL_FECSS_RDIF_DIS;
    openCfg->fecRDIFCtrlCmd.h_RdifSampleCount = gUdop.profileComCfg.h_NumOfAdcSamples;
}

static int32_t Udop_populateCtrlCfg(MMWave_CtrlCfg *ctrlCfg)
{
    T_RL_API_SENS_PER_CHIRP_CFG  chirpCfg;
    T_RL_API_SENS_PER_CHIRP_CTRL chirpCtrl;
    MMWave_ChirpHandle           chirpHandle;
    int32_t                      errCode;
    uint32_t                     i;

    Udop_adcBufConfig(gUdop.channelCfg.h_RxChCtrlBitMask, (uint32_t)gUdop.profileComCfg.h_NumOfAdcSamples * 2U);

    memset((void *)ctrlCfg, 0, sizeof(MMWave_CtrlCfg));

    ctrlCfg->frameCfg[0].profileHandle[0] = MMWave_addProfile(gUdop.ctrlHandle, &gUdop.profileComCfg,
                                                              &gUdop.profileTimeCfg, &errCode);
    if (ctrlCfg->frameCfg[0].profileHandle[0] == NULL)
    {
        CLI_write("Error: MMWave_addProfile failed [%d]\r\n", errCode);
        return -1;
    }

    /* One chirp definition; per-chirp parameter variation disabled */
    memset((void *)&chirpCfg, 0, sizeof(chirpCfg));
    memset((void *)&chirpCtrl, 0, sizeof(chirpCtrl));
    for (i = M_RL_SENS_PER_CHIRP_FREQ_START; i <= M_RL_SENS_PER_CHIRP_BPM_ENABLE; i++)
    {
        chirpCfg.h_ParamArrayLen[i] = 4U;
        chirpCfg.h_ParamRptCount[i] = 1U;
    }
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_FREQ_START]     = ((uint32_t)&gPerChirpLut->StartFreqLowRes[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_FREQ_SLOPE]     = ((uint32_t)&gPerChirpLut->ChirpSlope[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_IDLE_TIME]      = ((uint32_t)&gPerChirpLut->ChirpIdleTime[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_ADC_START_TIME] = ((uint32_t)&gPerChirpLut->ChirpAdcStartTime[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_TX_START_TIME]  = ((uint32_t)&gPerChirpLut->ChirpTxStartTime[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_TX_ENABLE]      = ((uint32_t)&gPerChirpLut->ChirpTxEn[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_ParamArrayStartAdd[M_RL_SENS_PER_CHIRP_BPM_ENABLE]     = ((uint32_t)&gPerChirpLut->ChirpBpmEn[0]) & M_RL_SENS_PER_CHIRP_LUT_ADD_MASK;
    chirpCtrl.h_PerChirpParamCtrl = M_RL_SENS_PER_CHIRP_CTRL_MAX;

    chirpHandle = MMWave_addChirp(ctrlCfg->frameCfg[0].profileHandle[0], &chirpCfg, &chirpCtrl, &errCode);
    if (chirpHandle == NULL)
    {
        CLI_write("Error: MMWave_addChirp failed [%d]\r\n", errCode);
        return -1;
    }

    ctrlCfg->frameCfg[0].frameCfg.h_NumOfChirpsInBurst  = gUdop.frameCfg.h_NumOfChirpsInBurst;
    ctrlCfg->frameCfg[0].frameCfg.c_NumOfChirpsAccum    = gUdop.frameCfg.c_NumOfChirpsAccum;
    ctrlCfg->frameCfg[0].frameCfg.w_BurstPeriodicity    = gUdop.frameCfg.w_BurstPeriodicity;
    ctrlCfg->frameCfg[0].frameCfg.h_NumOfBurstsInFrame  = gUdop.frameCfg.h_NumOfBurstsInFrame;
    ctrlCfg->frameCfg[0].frameCfg.w_FramePeriodicity    = gUdop.frameCfg.w_FramePeriodicity;
    ctrlCfg->frameCfg[0].frameCfg.h_NumOfFrames         = gUdop.frameCfg.h_NumOfFrames;
    ctrlCfg->frameCfg[0].frameCfg.w_FrameEvent0TimeCfg  = 0U;
    ctrlCfg->frameCfg[0].frameCfg.w_FrameEvent1TimeCfg  = 0U;
    ctrlCfg->frameCfg[0].tempCfg.h_TempCtrlBitMask      = 0x311U;

    return 0;
}

/**************************************************************************
 ************************** Factory calibration ***************************
 **************************************************************************/

/* Boot-time RF calibration at the centre of the chirp. Save/restore to flash is
 * intentionally not supported (no QSPI/flash driver is linked, saves RAM and
 * avoids re-writing flash on every sensorStart). */
static int32_t Udop_factoryCal(void)
{
    MMWave_calibCfg  calCfg;
    int32_t          errCode;
    int32_t          retVal;
    uint16_t         calRfFreq;

    memset((void *)&calCfg, 0, sizeof(calCfg));
    calCfg.isFactoryCalEnabled = true;

    /* All boot calibrations except RX IFA */
    calCfg.fecRFFactoryCalCmd.h_CalCtrlBitMask     = 0xCEU;
    calCfg.fecRFFactoryCalCmd.c_MiscCalCtrl        = 0x0U;
    calCfg.fecRFFactoryCalCmd.c_CalRxGainSel       = gUdop.factoryCal.rxGain;
    calCfg.fecRFFactoryCalCmd.c_CalTxBackOffSel[0] = gUdop.factoryCal.txBackoffSel;
    calCfg.fecRFFactoryCalCmd.c_CalTxBackOffSel[1] = gUdop.factoryCal.txBackoffSel;

    calRfFreq = (uint16_t)(gUdop.profileTimeCfg.w_ChirpRfFreqStart +
                ((((gUdop.chirpSlope * 256.0f) / 300.0f) * (gUdop.profileComCfg.h_ChirpRampEndTime * 0.1f)) / 2.0f));
    calCfg.fecRFFactoryCalCmd.h_CalRfFreq   = calRfFreq;
    calCfg.fecRFFactoryCalCmd.xh_CalRfSlope = 0x4DU; /* 2.2 MHz/us */

    if (gUdop.channelCfg.h_TxChCtrlBitMask == 0x3U)
    {
        calCfg.fecRFFactoryCalCmd.c_TxPwrCalTxEnaMask[0] = 0x3U;
        calCfg.fecRFFactoryCalCmd.c_TxPwrCalTxEnaMask[1] = 0x1U;
    }
    else
    {
        calCfg.fecRFFactoryCalCmd.c_TxPwrCalTxEnaMask[0] = (uint8_t)gUdop.channelCfg.h_TxChCtrlBitMask;
        calCfg.fecRFFactoryCalCmd.c_TxPwrCalTxEnaMask[1] = (uint8_t)gUdop.channelCfg.h_TxChCtrlBitMask;
    }

    calCfg.ptrAteCalibration = NULL;
    calCfg.isATECalibEfused  = gUdop.factoryCal.atecalibinEfuse;

    retVal = MMWave_factoryCalibConfig(gUdop.ctrlHandle, &calCfg, &errCode);
    if (retVal != SystemP_SUCCESS)
    {
        MMWave_ErrorLevel errorLevel;
        int16_t           mmWaveErrorCode;
        int16_t           subsysErrorCode;

        MMWave_decodeError(errCode, &errorLevel, &mmWaveErrorCode, &subsysErrorCode);
        CLI_write("Error: factory calibration failed [mmWave %d subsys %d]\r\n", mmWaveErrorCode, subsysErrorCode);
        return -1;
    }

    /* Runtime CLPC command mirrors the factory calibration settings */
    gUdop.txClpcCalCmd.c_CalMode              = 0x0U;
    gUdop.txClpcCalCmd.c_CalTxBackOffSel[0]   = calCfg.fecRFFactoryCalCmd.c_CalTxBackOffSel[0];
    gUdop.txClpcCalCmd.c_CalTxBackOffSel[1]   = calCfg.fecRFFactoryCalCmd.c_CalTxBackOffSel[1];
    gUdop.txClpcCalCmd.h_CalRfFreq            = calCfg.fecRFFactoryCalCmd.h_CalRfFreq;
    gUdop.txClpcCalCmd.xh_CalRfSlope          = calCfg.fecRFFactoryCalCmd.xh_CalRfSlope;
    gUdop.txClpcCalCmd.c_TxPwrCalTxEnaMask[0] = calCfg.fecRFFactoryCalCmd.c_TxPwrCalTxEnaMask[0];
    gUdop.txClpcCalCmd.c_TxPwrCalTxEnaMask[1] = calCfg.fecRFFactoryCalCmd.c_TxPwrCalTxEnaMask[1];

    return 0;
}

/**************************************************************************
 ************************ Configuration checks ****************************
 **************************************************************************/

static float Udop_activeFrameTimeUs(void)
{
    float chirpUs = (gUdop.profileTimeCfg.h_ChirpIdleTime + gUdop.profileComCfg.h_ChirpRampEndTime) * 0.1f;
    float burstUs = chirpUs * gUdop.frameCfg.h_NumOfChirpsInBurst;

    if (gUdop.frameCfg.h_NumOfBurstsInFrame > 1U)
    {
        return (gUdop.burstPeriodUs * (gUdop.frameCfg.h_NumOfBurstsInFrame - 1U)) + burstUs;
    }
    return burstUs;
}

static int32_t Udop_validateConfig(void)
{
    float    adcTimeUs, adcEndUs, rampEndUs, bwGHz, maxFreqGHz, chirpUs, burstUs, spiMs, idleMs;
    uint32_t total;

    if ((gUdop.numRxAntennas == 0U) || (gUdop.numTxAntennas == 0U))
    {
        CLI_write("Error: channelCfg missing or no RX/TX enabled\r\n");
        return -1;
    }
    if ((gUdop.profileComCfg.h_NumOfAdcSamples % 8U) != 0U)
    {
        /* ADC buffer RX offsets are 16 byte aligned; keep the chirp contiguous */
        CLI_write("Error: NumOfAdcSamples must be a multiple of 8\r\n");
        return -1;
    }
    if (gUdop.frameCfg.c_NumOfChirpsAccum != 0U)
    {
        CLI_write("Error: NumOfChirpsAccum must be 0 for raw ADC capture\r\n");
        return -1;
    }
    if ((gUdop.profileComCfg.c_ChirpTxMimoPatSel != UDOP_MIMO_OFF) &&
        (gUdop.profileComCfg.c_ChirpTxMimoPatSel != UDOP_MIMO_TDM) &&
        (gUdop.profileComCfg.c_ChirpTxMimoPatSel != UDOP_MIMO_BPM))
    {
        CLI_write("Error: ChirpTxMimoPatSel must be 0 (off), 1 (TDM) or 4 (BPM)\r\n");
        return -1;
    }
    if ((gUdop.profileComCfg.c_ChirpTxMimoPatSel != UDOP_MIMO_OFF) &&
        ((gUdop.channelCfg.h_TxChCtrlBitMask != 0x3U) || ((gUdop.chirpsPerFrame % 2U) != 0U)))
    {
        CLI_write("Error: TDM/BPM MIMO needs TX mask 3 and an even number of chirps per frame\r\n");
        return -1;
    }

    /* Frame must fit the static buffer */
    total = gUdop.geom.pktBytes;
    if (gUdop.bytesPerFrame > UDOP_FRAME_BUF_BYTES)
    {
        CLI_write("Error: ADC frame is %u bytes, buffer is %u bytes (UDOP_FRAME_BUF_BYTES)\r\n",
                  gUdop.bytesPerFrame, UDOP_FRAME_BUF_BYTES);
        return -1;
    }

    /* ADC sampling window must end before the ramp ends */
    adcTimeUs = gUdop.profileComCfg.h_NumOfAdcSamples / gUdop.adcSampRateMHz;
    adcEndUs  = ((gUdop.profileTimeCfg.h_ChirpAdcStartTime >> 10) / gUdop.adcSampRateMHz) + adcTimeUs;
    rampEndUs = gUdop.profileComCfg.h_ChirpRampEndTime * 0.1f;
    if (adcEndUs > rampEndUs)
    {
        CLI_write("Error: ADC window ends at %.2f us, after ramp end %.2f us\r\n", (double)adcEndUs, (double)rampEndUs);
        return -1;
    }

    /* Burst must fit its period */
    chirpUs = (gUdop.profileTimeCfg.h_ChirpIdleTime + gUdop.profileComCfg.h_ChirpRampEndTime) * 0.1f;
    burstUs = chirpUs * gUdop.frameCfg.h_NumOfChirpsInBurst;
    if ((gUdop.frameCfg.h_NumOfBurstsInFrame > 1U) && (burstUs > gUdop.burstPeriodUs))
    {
        CLI_write("Error: burst takes %.1f us, BurstPeriodicity is %.1f us\r\n", (double)burstUs, (double)gUdop.burstPeriodUs);
        return -1;
    }

    /* xWRL6432AOP RF band is 57.0 .. 63.5 GHz */
    bwGHz      = rampEndUs * gUdop.chirpSlope * 1.0e-3f;
    maxFreqGHz = (gUdop.chirpSlope < 0.0f) ? gUdop.startFreq : (gUdop.startFreq + bwGHz);
    if ((gUdop.isDevAOP != 0U) && ((maxFreqGHz > MAX_AOP_FREQ_GHZ) || (gUdop.startFreq < UDOP_MIN_AOP_FREQ_GHZ)))
    {
        CLI_write("Error: chirp spans %.2f..%.2f GHz, AOP allows 57.0..63.5 GHz\r\n",
                  (double)gUdop.startFreq, (double)maxFreqGHz);
        return -1;
    }

    if (gUdop.isDevAOP != 0U)
    {
        /* Same ADC saturation heuristic as the SDK demo (limited TX/RX isolation on AOP) */
        float rxSatFactor = gUdop.factoryCal.rxGain - (gUdop.factoryCal.txBackoffSel / 2.0f) -
                            (6.0f * gUdop.profileComCfg.c_ChirpRxHpfSel) + (20.0f * log10f(fabsf(gUdop.chirpSlope) / 100.0f));
        float rxSatLimit  = (gUdop.startFreq < 61.0f) ? 23.5f : 30.5f;

        if (gUdop.profileComCfg.c_ChirpTxMimoPatSel == UDOP_MIMO_BPM)
        {
            CLI_write("Warning: TI does not recommend BPM-MIMO on 6432AOP (TX/RX leakage can saturate the ADC). "
                      "Use extra TX backoff and check the raw data for clipping.\r\n");
        }
        if (rxSatFactor > rxSatLimit)
        {
            CLI_write("Warning: ADC saturation risk (factor %.1f > %.1f). Increase TX backoff or HPF corner.\r\n",
                      (double)rxSatFactor, (double)rxSatLimit);
        }
    }

    /* Per frame the HWA chain (a few ms) and the SPI packet must fit in the frame idle time:
     * the next frame overwrites the ADC frame buffer. SPI at the nominal host clock (+10%). */
    spiMs  = ((float)total * 8.0f * 1.1f * 1000.0f) / (float)UDOP_SPI_HOST_CLK_HZ;
    idleMs = gUdop.framePeriodMs - (Udop_activeFrameTimeUs() / 1000.0f);
    if (idleMs <= 0.0f)
    {
        CLI_write("Error: chirping (%.2f ms) does not fit in the frame period (%.2f ms)\r\n",
                  (double)(Udop_activeFrameTimeUs() / 1000.0f), (double)gUdop.framePeriodMs);
        return -1;
    }
    if ((spiMs + UDOP_PROC_BUDGET_MS) > idleMs)
    {
        CLI_write("Warning: processing (~%.0f ms) + SPI (~%.1f ms @%u Hz) exceed the frame idle time %.1f ms\r\n",
                  (double)UDOP_PROC_BUDGET_MS, (double)spiMs, UDOP_SPI_HOST_CLK_HZ, (double)idleMs);
    }

    return 0;
}

float Udop_rangeResM(void)
{
    float fs    = gUdop.adcSampRateMHz * 1.0e6f;
    float slope = gUdop.chirpSlope * 1.0e12f;

    if ((gUdop.profileComCfg.h_NumOfAdcSamples == 0U) || (slope == 0.0f))
    {
        return 0.0f;                                /* chirp profile not configured yet */
    }
    return (fs / gUdop.profileComCfg.h_NumOfAdcSamples) * UDOP_SPEED_OF_LIGHT / (2.0f * slope);
}

void Udop_printSummary(void)
{
    const Udop_Geom *g = &gUdop.geom;
    Udop_Cfg cfg;
    float    fs     = gUdop.adcSampRateMHz * 1.0e6f;
    float    slope  = gUdop.chirpSlope * 1.0e12f;              /* Hz/s */
    float    bwAdc  = slope * (gUdop.profileComCfg.h_NumOfAdcSamples / fs);
    /* Real sampling: IF band 0..Fs/2, ~90% usable with the long DFE FIR */
    float    rangeMax = (0.9f * (fs / 2.0f) * UDOP_SPEED_OF_LIGHT) / (2.0f * slope);

    Udop_cfgGet(&cfg);
    CLI_write("ADC frame        : %u samples x %u chirps x %u RX = %u bytes (buffer %u)\r\n",
              gUdop.profileComCfg.h_NumOfAdcSamples, gUdop.chirpsPerFrame, gUdop.numRxAntennas,
              gUdop.bytesPerFrame, UDOP_FRAME_BUF_BYTES);
    CLI_write("MIMO             : %s, %u TX x %u RX = %u virtual antennas, %u loops\r\n",
              (gUdop.profileComCfg.c_ChirpTxMimoPatSel == UDOP_MIMO_TDM) ? "TDM" :
              ((gUdop.profileComCfg.c_ChirpTxMimoPatSel == UDOP_MIMO_BPM) ? "BPM" : "off"),
              g->numTx, g->numRx, g->numVa, g->numLoops);
    CLI_write("Fs / B(ADC)      : %.3f MHz / %.2f GHz\r\n", (double)gUdop.adcSampRateMHz, (double)(bwAdc * 1.0e-9f));
    CLI_write("Range bins       : %u x %.2f cm (max %.2f m)\r\n", g->numRangeBins, (double)(g->rangeResM * 100.0f),
              (double)rangeMax);
    CLI_write("Doppler bins     : %u x %.3f m/s (+/-%.2f m/s)\r\n", g->numLoops, (double)g->velResMps,
              (double)g->vMaxMps);
    CLI_write("HWA chain        : range FFT %u (Hann) -> %s%s-> Doppler FFT %u (Hann) + |.|, HWA 1.2 @ 80 MHz\r\n",
              g->numSamples, (cfg.clutterRemoval != 0U) ? "clutter removal " : "",
              (g->isBpm != 0U) ? "BPM decode " : "", g->numLoops);
    CLI_write("SPI packet       : %u bytes/frame (%s)\r\n", g->pktBytes,
              (cfg.outputMode == 4U) ? "complex bin only [Doppler][TX][RX]" :
              ((cfg.outputMode & 3U) == 3U) ? "micro-Doppler + range-Doppler map + complex bin" :
              (((cfg.outputMode & 3U) == 2U) ? "micro-Doppler + complex bin [Doppler][TX][RX]" :
              (((cfg.outputMode & 3U) == 1U) ? "micro-Doppler + range-Doppler map" : "micro-Doppler")));
    CLI_write("Frame active/per : %.2f ms / %.2f ms\r\n",
              (double)(Udop_activeFrameTimeUs() / 1000.0f), (double)gUdop.framePeriodMs);
}

/**************************************************************************
 **************************** Start / stop ********************************
 **************************************************************************/

static int32_t Udop_startInternal(void);

/* Raw ADC frame geometry of the current chirp/frame configuration */
void Udop_captureGeometry(void)
{
    gUdop.chirpsPerFrame = (uint32_t)gUdop.frameCfg.h_NumOfChirpsInBurst * gUdop.frameCfg.h_NumOfBurstsInFrame;
    gUdop.bytesPerChirp  = (uint32_t)gUdop.profileComCfg.h_NumOfAdcSamples * gUdop.numRxAntennas * sizeof(int16_t);
    gUdop.bytesPerFrame  = gUdop.bytesPerChirp * gUdop.chirpsPerFrame;
}

int32_t Udop_sensorStart(void)
{
    int32_t retVal;

    SemaphoreP_pend(&gUdop.ctrlLock, SystemP_WAIT_FOREVER);
    retVal = Udop_startInternal();
    SemaphoreP_post(&gUdop.ctrlLock);
    return retVal;
}

static int32_t Udop_startInternal(void)
{
    int32_t               errCode;
    MMWave_CalibrationCfg calibrationCfg;
    MMWave_ErrorLevel     errorLevel;
    int16_t               mmWaveErrorCode;
    int16_t               subsysErrorCode;

    if (gUdop.sensorStarted != 0U)
    {
        CLI_write("Error: sensor already started, issue sensorStop first\r\n");
        return -1;
    }
    if (gUdop.ctrlHandle == NULL)
    {
        CLI_write("Error: mmWave front end not initialized (boot the flashed appimage: the ROM loader starts the "
                  "RFS firmware). udopSelfTest runs the HWA chain without it.\r\n");
        return -1;
    }

    Udop_captureGeometry();

    /* HWA chain geometry + paramsets first: the SPI budget check needs the packet size */
    if ((Udop_hwaConfig() != 0) || (Udop_validateConfig() != 0))
    {
        return -1;
    }

    /* Controlled ramp-down slope (same formula as the SDK demo) */
    {
        float scale        = 65536.0f / (3.0f * 100.0f * 100.0f);
        float rfBandwidth  = (gUdop.profileComCfg.h_ChirpRampEndTime * 0.1f) * gUdop.chirpSlope;
        float rampDownTime = fminf((gUdop.profileTimeCfg.h_ChirpIdleTime * 0.1f) - 1.0f, 6.0f);
        gUdop.profileComCfg.h_CrdNSlopeMag = (uint16_t)fabsf((scale * rfBandwidth / rampDownTime) + 0.5f);
    }

    /* TX enables: TDM ignores this and alternates TX0/TX1 per chirp; BPM keeps both on
     * and flips TX1 phase on odd chirps. Static BPM select is not used. */
    gUdop.profileTimeCfg.h_ChirpTxEnSel    = gUdop.channelCfg.h_TxChCtrlBitMask;
    gUdop.profileTimeCfg.h_ChirpTxBpmEnSel = 0U;

    /* FECSS RF power on with RDIF clock (as the SDK demo) */
    gUdop.channelCfg.c_MiscCtrl = 1U << M_RL_RF_MISC_CTRL_RDIF_CLK;
    errCode = rl_fecssRfPwrOnOff(M_DFP_DEVICE_INDEX_0, &gUdop.channelCfg);
    if (errCode != M_DFP_RET_CODE_OK)
    {
        CLI_write("Error: FECSS RF power on failed [%d]\r\n", errCode);
        return -1;
    }

    if (Udop_factoryCal() != 0)
    {
        return -1;
    }

    Udop_populateOpenCfg(&gUdop.openCfg);
    if (MMWave_open(gUdop.ctrlHandle, &gUdop.openCfg, &errCode) < 0)
    {
        MMWave_decodeError(errCode, &errorLevel, &mmWaveErrorCode, &subsysErrorCode);
        CLI_write("Error: MMWave_open failed [mmWave %d subsys %d]\r\n", mmWaveErrorCode, subsysErrorCode);
        return -1;
    }
    gUdop.openDone = 1U;

    if (Udop_populateCtrlCfg(&gUdop.ctrlCfg) != 0)
    {
        return -1;
    }
    if (MMWave_config(gUdop.ctrlHandle, &gUdop.ctrlCfg, &errCode) < 0)
    {
        MMWave_decodeError(errCode, &errorLevel, &mmWaveErrorCode, &subsysErrorCode);
        CLI_write("Error: MMWave_config failed [mmWave %d subsys %d]\r\n", mmWaveErrorCode, subsysErrorCode);
        return -1;
    }

    /* EDMA must be armed before the first chirp */
    if (Udop_streamArm() != 0)
    {
        return -1;
    }

    memset((void *)&calibrationCfg, 0, sizeof(calibrationCfg));
    calibrationCfg.chirpCalibrationCfg.enableCalibration    = false;
    calibrationCfg.chirpCalibrationCfg.enablePeriodicity    = false;
    calibrationCfg.chirpCalibrationCfg.periodicTimeInFrames = 10U;

    if (MMWave_start(gUdop.ctrlHandle, &calibrationCfg, &gUdop.startCfg, &errCode) < 0)
    {
        MMWave_decodeError(errCode, &errorLevel, &mmWaveErrorCode, &subsysErrorCode);
        CLI_write("Error: MMWave_start failed [mmWave %d subsys %d]\r\n", mmWaveErrorCode, subsysErrorCode);
        Udop_streamDisarm();
        return -1;
    }

    gUdop.sensorStarted = 1U;
    /* No summary print here: the first frame is clocked out while the CLI would still be
     * printing, and the polled UART traffic starves the MCSPI DMA (TX underflow). The
     * summary is available with rawAdcStatus. */
    return 0;
}

/* fromStream = 1: called by the stream task right after the last requested frame was
 * sent (NumOfFrames reached), i.e. already in the frame idle time. */
static int32_t Udop_stopInternal(uint8_t fromStream)
{
    T_RL_API_SENSOR_STATUS_RSP st;
    int32_t  errCode;
    uint32_t waitMs;
    uint32_t startCount;
    uint32_t lastStarts;
    uint32_t quietMs = 0U;
    uint32_t quietNeedMs = (uint32_t)gUdop.framePeriodMs + 10U;
    uint8_t  running = 1U;

    SemaphoreP_pend(&gUdop.ctrlLock, SystemP_WAIT_FOREVER);
    if (gUdop.sensorStarted == 0U)
    {
        SemaphoreP_post(&gUdop.ctrlLock);
        return 0;
    }

    /* Stop handing frames to the HWA chain, let the frame in progress finish (processing + SPI) */
    gUdop.stopReq = 1U;
    for (waitMs = 0U; (gUdop.busy != 0U) && (fromStream == 0U) && (waitMs < (2U * UDOP_SPI_TIMEOUT_MS)); waitMs++)
    {
        ClockP_usleep(1000U);
    }

    if (fromStream == 0U)
    {
        /* Issue the stop right after a frame completes so it lands in the idle time */
        startCount = gUdop.framesCaptured;
        for (waitMs = 0U; (gUdop.framesCaptured == startCount) && (waitMs < ((uint32_t)gUdop.framePeriodMs * 2U + 20U)); waitMs++)
        {
            ClockP_usleep(1000U);
        }
        running = (gUdop.framesCaptured != startCount) ? 1U : 0U;
    }
    if (running == 0U)
    {
        /* Should not happen (the front end runs infinite frames). A stop issued now stays
         * latched in the idle frame timer and ends the next run after one frame. */
        CLI_write("Warning: frame timer already idle; power-cycle if the next run stops after 1 frame\r\n");
    }

    /* Stop at the frame boundary (also clears the control module's STARTED state) and wait
     * until the frame timer has honoured it: no new frame start for one frame period. */
    (void)MMWave_stop(gUdop.ctrlHandle, &errCode);
    lastStarts = gUdop.frameStartCnt;
    for (waitMs = 0U; (running != 0U) && (quietMs < quietNeedMs) && (waitMs < ((uint32_t)gUdop.framePeriodMs * 4U + 50U)); waitMs++)
    {
        ClockP_usleep(1000U);
        quietMs = (gUdop.frameStartCnt == lastStarts) ? (quietMs + 1U) : 0U;
        lastStarts = gUdop.frameStartCnt;
    }
    memset((void *)&st, 0, sizeof(st));
    (void)rl_sensStatusGet(M_DFP_DEVICE_INDEX_0, &st);
    if ((running != 0U) && (((st.c_FrameStartStopStatus >> 1) & 1U) == 0U))
    {
        CLI_write("Warning: frame stop not honoured (frameCount %u)\r\n", st.h_FrameCount);
    }

    (void)MMWave_close(gUdop.ctrlHandle, &errCode);
    (void)MMWave_delProfile(gUdop.ctrlHandle, gUdop.ctrlCfg.frameCfg[0].profileHandle[0], &errCode);
    gUdop.openDone = 0U;

    Udop_streamDisarm();
    Udop_busyHigh();

    gUdop.sensorStarted = 0U;
    CLI_write("Stopped: captured %u, processed %u, sent %u, overrun %u, dropped %u, spiErr %u\r\n",
              (gUdop.numFramesReq != 0U) && (gUdop.framesCaptured > gUdop.numFramesReq) ? gUdop.numFramesReq : gUdop.framesCaptured,
              gUdop.framesProcessed, gUdop.framesSent, gUdop.overrunCnt, gUdop.droppedCnt, gUdop.spiErrCnt);
    SemaphoreP_post(&gUdop.ctrlLock);
    return 0;
}

int32_t Udop_sensorStop(void)
{
    return Udop_stopInternal(0U);
}

int32_t Udop_sensorAutoStop(void)
{
    return Udop_stopInternal(1U);
}

/**************************************************************************
 ******************************** Init ************************************
 **************************************************************************/

static int32_t Udop_mmWaveInit(void)
{
    MMWave_InitCfg    initCfg;
    MMWave_ErrorLevel errorLevel;
    int16_t           mmWaveErrorCode;
    int16_t           subsysErrorCode;
    int32_t           errCode;

    memset((void *)&initCfg, 0, sizeof(initCfg));
    initCfg.iswarmstart = false;

    gUdop.ctrlHandle = MMWave_init(&initCfg, &errCode);
    if (gUdop.ctrlHandle == NULL)
    {
        MMWave_decodeError(errCode, &errorLevel, &mmWaveErrorCode, &subsysErrorCode);
        CLI_write("Error: MMWave_init failed [mmWave %d subsys %d]\r\n", mmWaveErrorCode, subsysErrorCode);
        return -1;
    }
    return 0;
}

/* The gesture buffers (.gestbuf, linker.cmd) are not loaded, so the boot loader never writes them: their
 * RAM keeps an invalid ECC until written in full words, and byte stores to such words get lost (the int8
 * model input). Zero them with 32-bit stores before use. */
extern uint32_t __GESTBUF_START, __GESTBUF_END;

static void Udop_gestBufInit(void)
{
    volatile uint32_t *p = &__GESTBUF_START;

    while (p < &__GESTBUF_END)
    {
        *p++ = 0U;
    }
}

void Udop_main(void *args)
{
    Udop_gestBufInit();                             /* before anything uses .gestbuf */
    Drivers_open();
    Board_driversOpen();
    Diag_init();                                    /* fault capture (RAM + polled UART) */
    Udop_cliInit();                                 /* UART RX task + TX lock, before any CLI_write */

    /* HWASS shared RAM, TPCC A/B and FECSS SHRAM are not initialized by the RBL */
    SOC_memoryInit(SOC_RCM_MEMINIT_HWA_SHRAM_INIT | SOC_RCM_MEMINIT_TPCCA_INIT | SOC_RCM_MEMINIT_TPCCB_INIT |
                   SOC_RCM_MEMINIT_FECSS_SHRAM_INIT | SOC_RCM_MEMINIT_APPSS_SHRAM0_INIT | SOC_RCM_MEMINIT_APPSS_SHRAM1_INIT);

    (void)SemaphoreP_constructMutex(&gUdop.ctrlLock);
    Udop_cfgDefaults(&gUdop.cfg);
    gUdop.isDevAOP = SOC_isDeviceAOP();
    gUdop.factoryCal.atecalibinEfuse = (SOC_rcmReadSynthTrimValid() == UDOP_RF_SYNTH_TRIM_VALID);

    /* SPI_BUSY idles high, MCSPI + EDMA + stream task */
    Udop_streamInit();

    /* M1 radar-text matcher task (int8 CMSIS-NN encoder + label bank) on the micro-Doppler of every frame */
    M1_init();

    /* Without the front end (e.g. a debugger load that skipped the ROM loader, which starts the RFS
     * firmware) the CLI still runs: sensorStart is refused, udopSelfTest exercises the HWA chain. */
    if (Udop_mmWaveInit() != 0)
    {
        gUdop.ctrlHandle = NULL;
    }

    /* After a CPU-only reset (debugger reload, warm reset) the front-end frame timer may still
     * be running frames of the previous session. Stop it at a frame boundary so the first
     * sensorStart finds an idle front end. */
    {
        T_RL_API_SENSOR_STATUS_RSP st0, st1;
        T_RL_API_SENSOR_STOP_CMD   stopCmd;
        uint32_t                   i;

        if (gUdop.ctrlHandle == NULL)
        {
            goto frontEndDone;
        }
        memset((void *)&st0, 0, sizeof(st0));
        memset((void *)&st1, 0, sizeof(st1));
        (void)rl_sensStatusGet(M_DFP_DEVICE_INDEX_0, &st0);
        ClockP_usleep(20000U);
        (void)rl_sensStatusGet(M_DFP_DEVICE_INDEX_0, &st1);
        if ((st0.w_FramePeriodTimerVal != st1.w_FramePeriodTimerVal) || (st0.h_FrameCount != st1.h_FrameCount))
        {
            memset((void *)&stopCmd, 0, sizeof(stopCmd));
            stopCmd.c_FrameStopMode = M_RL_SENS_STOP_FRAME;
            (void)rl_sensSensorStop(M_DFP_DEVICE_INDEX_0, &stopCmd);
            for (i = 0U; i < 100U; i++)      /* up to 1 s for the current frame to end */
            {
                ClockP_usleep(10000U);
                (void)rl_sensStatusGet(M_DFP_DEVICE_INDEX_0, &st1);
                if (((st1.c_FrameStartStopStatus >> 1) & 1U) != 0U)
                {
                    break;
                }
            }
        }
    }
frontEndDone:
    if (gUdop.factoryCal.atecalibinEfuse == false)
    {
        CLI_write("Error: device is not RF-trimmed\r\n");
    }

    /* This task (created at UDOP_CLI_TASK_PRI) now becomes the CLI */
    Udop_cliRun();
}
