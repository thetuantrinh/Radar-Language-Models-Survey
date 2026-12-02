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
 * Raw ADC capture, per-frame HWA processing and SPI output.
 *
 *  ADC buffer --(TPCC_B ch 1, one array per CHIRP_AVAIL event)--> ADC frame buffer
 *  last chirp of the frame -> EDMA final TCC interrupt -> stream task
 *  stream task: micro-Doppler on the HWA (udop_hwa.c, frame idle time) -> packet
 *               -> SPI_BUSY low, MCSPI peripheral DMA transfer (FTDI is the master), SPI_BUSY high
 *
 * ADC frame buffer layout (int16, TI order):
 *  [chirp 0 .. chirpsPerFrame-1][rx 0 .. numRx-1][sample 0 .. numAdcSamples-1]
 *  TDM: chirp c = loop c/2, TX (c%2). BPM: even chirp = TX0+TX1, odd chirp = TX0-TX1.
 * The packet (udop.h) is sent as 32-bit SPI words, MSB first.
 */

#include <stdint.h>
#include <string.h>

#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/HwiP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/SemaphoreP.h>
#include <kernel/dpl/AddrTranslateP.h>
#include <drivers/edma.h>
#include <drivers/gpio.h>
#include <drivers/mcspi.h>
#include <drivers/mcspi/v0/dma/mcspi_dma.h>
#include <drivers/mcspi/v0/dma/edma/mcspi_dma_edma.h>
#include <drivers/pinmux.h>
#include <drivers/soc.h>
#include <drivers/hw_include/cslr_soc.h>

#include "FreeRTOS.h"
#include "task.h"

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"

#include "udop.h"
#include "m1.h"
#include "diag.h"

/* EDMA TPCC_B resources for the chirp copy (TPCC_A is left to the MCSPI DMA). The channel number is fixed by the
 * CHIRP_AVAIL hardware event; TCC and PaRAM use the same index (SDK convention). */
#define UDOP_EDMA_CHIRP_CH          (EDMA_APPSS_TPCC_B_EVT_CHIRP_AVAIL_IRQ)
#define UDOP_EDMA_QUEUE             (0U)
#define UDOP_EDMA_PARAM_OFFSET      (0x4000U)   /* PaRAM base inside the TPCC */
#define UDOP_EDMA_PARAM_SIZE        (32U)

/* MCSPI: peripheral (slave) mode, the FTDI MPSSE provides SCLK/CS.
 * FAST_CLK (160 MHz) functional clock leaves margin for host SCLK up to 30 MHz. */
#define CONFIG_MCSPI0               (0U)
#define CONFIG_MCSPI_NUM_INSTANCES  (1U)
#define UDOP_MCSPI_FCLK_HZ          (160000000U)
#define UDOP_MCSPI_EDMA_RX_CH       (EDMA_APPSS_TPCC_A_EVT_SPI1_DMA_RX_REQ)
#define UDOP_MCSPI_EDMA_TX_CH       (EDMA_APPSS_TPCC_A_EVT_SPI1_DMA_TX_REQ)

/**************************************************************************
 ****************************** Buffers ***********************************
 **************************************************************************/

/* Raw ADC frame (input of the HWA chain) and the SPI packet built from it */
static uint8_t gUdopAdcBuf[UDOP_FRAME_BUF_BYTES] __attribute__((aligned(32)));
static uint8_t gUdopPkt[UDOP_PKT_MAX_BYTES] __attribute__((aligned(32)));

/**************************************************************************
 *********************** MCSPI driver instance ****************************
 **************************************************************************/

static MCSPI_Object gMcspiObjects[CONFIG_MCSPI_NUM_INSTANCES];

static MCSPI_Attrs gMcspiAttrs[CONFIG_MCSPI_NUM_INSTANCES] =
{
    {
        .baseAddr     = CSL_MCU_MCSPI0_CFG_BASE,
        .inputClkFreq = UDOP_MCSPI_FCLK_HZ,
        .intrNum      = 30,
        .operMode     = MCSPI_OPER_MODE_DMA,
        .intrPriority = 4U,
        .chMode       = MCSPI_CH_MODE_SINGLE,
        .pinMode      = MCSPI_PINMODE_4PIN,
        .initDelay    = MCSPI_INITDLY_0,
    },
};

MCSPI_Config gMcspiConfig[CONFIG_MCSPI_NUM_INSTANCES] =
{
    { &gMcspiAttrs[CONFIG_MCSPI0], &gMcspiObjects[CONFIG_MCSPI0] },
};
uint32_t gMcspiConfigNum = CONFIG_MCSPI_NUM_INSTANCES;

static McspiDma_EdmaArgs gMcspiEdmaArgs =
{
    .drvHandle = (void *)&gEdmaConfig[CONFIG_EDMA0],
};

MCSPI_DmaConfig gMcspiDmaConfig[CONFIG_MCSPI_NUM_INSTANCES] =
{
    { .fxns = &gMcspiDmaEdmaFxns, .mcspiDmaArgs = (void *)&gMcspiEdmaArgs },
};
uint32_t gMcspiDmaConfigNum = CONFIG_MCSPI_NUM_INSTANCES;

static void Udop_spiDoneCb(MCSPI_Handle handle, MCSPI_Transaction *transaction);

/* Callback mode: MCSPI_transfer() returns once the DMA is armed, so SPI_BUSY can be
 * lowered only after the first word is already in the TX register. */
static MCSPI_OpenParams gMcspiOpenParams =
{
    .transferMode        = MCSPI_TRANSFER_MODE_CALLBACK,
    .transferTimeout     = SystemP_WAIT_FOREVER,
    .transferCallbackFxn = Udop_spiDoneCb,
    .loopback            = MCSPI_LOOPBACK_DISABLE,
    .msMode              = MCSPI_MS_MODE_PERIPHERAL,
    .mcspiDmaIndex       = 0,
};

/* Same line/polarity setup as the SDK and Toolbox SPI streaming examples */
static MCSPI_ChConfig gMcspiChCfg =
{
    .chNum            = MCSPI_CHANNEL_0,
    .frameFormat      = MCSPI_FF_POL0_PHA0,
    .bitRate          = 15000000,           /* unused in peripheral mode */
    .csPolarity       = MCSPI_CS_POL_LOW,
    .trMode           = MCSPI_TR_MODE_TX_RX,/* completion on RX => last word really left the pin */
    .inputSelect      = MCSPI_IS_D1,
    .dpe0             = MCSPI_DPE_ENABLE,
    .dpe1             = MCSPI_DPE_DISABLE,
    .slvCsSelect      = MCSPI_SLV_CS_SELECT_0,
    .startBitEnable   = FALSE,
    .startBitPolarity = MCSPI_SB_POL_LOW,
    .csIdleTime       = MCSPI_TCS0_0_CLK,
    .defaultTxData    = 0x0U,
};

static MCSPI_DmaChConfig gMcspiDmaChCfg =
{
    .edmaRxChId = UDOP_MCSPI_EDMA_RX_CH,
    .edmaTxChId = UDOP_MCSPI_EDMA_TX_CH,
};

static MCSPI_Handle      gMcspiHandle = NULL;
static SemaphoreP_Object gSpiDoneSem;
static volatile uint32_t gSpiDoneStatus;

/* MCSPIA pads (I2C is not used in this build, so AG/AH are free) */
static Pinmux_PerCfg_t gPinMuxSpiCfg[] =
{
    { PIN_PAD_AG, (PIN_MODE(0) | PIN_PULL_DISABLE) }, /* MCSPIA_CLK  */
    { PIN_PAD_AI, (PIN_MODE(0) | PIN_PULL_DISABLE) }, /* MCSPIA_MOSI */
    { PIN_PAD_AJ, (PIN_MODE(0) | PIN_PULL_DISABLE) }, /* MCSPIA_MISO */
    { PIN_PAD_AH, (PIN_MODE(0) | PIN_PULL_DISABLE) }, /* MCSPIA_CS0  */
    { PINMUX_END, PINMUX_END }
};

/**************************************************************************
 **************************** Local state *********************************
 **************************************************************************/

static uint32_t        gBusyGpioBase;
static uint32_t        gEdmaBase;      /* TPCC_B: chirp copy */
static uint32_t        gEdmaRegion;
static uint32_t        gSpiEdmaBase;   /* TPCC_A: MCSPI TX/RX DMA */
static uint32_t        gSpiEdmaRegion;
static uint32_t        gChirpDmaCh   = UDOP_EDMA_CHIRP_CH;
static uint32_t        gChirpTcc     = UDOP_EDMA_CHIRP_CH;
static uint32_t        gChirpParam   = UDOP_EDMA_CHIRP_CH;
static uint32_t        gChirpLinkParam = EDMA_RESOURCE_ALLOC_ANY;
static Edma_IntrObject gChirpIntrObj;
static HwiP_Object     gFrameStartHwiObj;

static TaskHandle_t    gStreamTask;
static StaticTask_t    gStreamTaskObj;
static StackType_t     gStreamTaskStack[UDOP_STREAM_TASK_STACK_WORDS] __attribute__((aligned(32)));

/**************************************************************************
 ****************************** SPI_BUSY **********************************
 **************************************************************************/

/* udopSelfTest: synthetic frame in the ADC buffer, processed into the packet buffer (sensor stopped) */
int16_t *Udop_adcBuf(void)
{
    return (int16_t *)gUdopAdcBuf;
}

uint8_t *Udop_pktBuf(void)
{
    return gUdopPkt;
}

void Udop_busyHigh(void)
{
    GPIO_pinWriteHigh(gBusyGpioBase, GPIO_SPI_BUSY_PIN);
}

static inline void Udop_busyLow(void)
{
    GPIO_pinWriteLow(gBusyGpioBase, GPIO_SPI_BUSY_PIN);
}

/**************************************************************************
 ******************************** MCSPI ***********************************
 **************************************************************************/

static int32_t Udop_mcspiOpen(void)
{
    int32_t status;

    gMcspiHandle = MCSPI_open(CONFIG_MCSPI0, &gMcspiOpenParams);
    if (gMcspiHandle == NULL)
    {
        return SystemP_FAILURE;
    }
    status = MCSPI_chConfig(gMcspiHandle, &gMcspiChCfg);
    if (status == SystemP_SUCCESS)
    {
        status = MCSPI_dmaChConfig(gMcspiHandle, &gMcspiChCfg, &gMcspiDmaChCfg);
    }
    return status;
}

static void Udop_mcspiClose(void)
{
    if (gMcspiHandle != NULL)
    {
        (void)MCSPI_dmaClose(gMcspiHandle, &gMcspiChCfg);
        MCSPI_close(gMcspiHandle);
        gMcspiHandle = NULL;
    }
}

/* Clear stale MCSPI TCC completions and re-evaluate the region interrupt, so a completion
 * that nobody serviced cannot keep the TPCC interrupt line from asserting again. */
static void Udop_edmaIntrKick(void)
{
    uintptr_t key = HwiP_disable();

    EDMAClrIntrRegion(gSpiEdmaBase, gSpiEdmaRegion, gMcspiDmaChCfg.edmaTccRx);
    EDMAClrIntrRegion(gSpiEdmaBase, gSpiEdmaRegion, gMcspiDmaChCfg.edmaTccTx);
    HW_WR_REG32(gSpiEdmaBase + EDMA_TPCC_IEVAL(gSpiEdmaRegion), 1U);
    HW_WR_REG32(gEdmaBase + EDMA_TPCC_IEVAL(gEdmaRegion), 1U);
    HwiP_restore(key);
}

static void Udop_spiDoneCb(MCSPI_Handle handle, MCSPI_Transaction *transaction)
{
    gSpiDoneStatus = transaction->status;
    SemaphoreP_post(&gSpiDoneSem);
}

/* Clock out len bytes (multiple of 4) in FTDI sized chunks, BUSY low while a chunk is armed */
static int32_t Udop_spiSend(uint8_t *buf, uint32_t len)
{
    MCSPI_Transaction trans;
    uint32_t          offset = 0U;
    uint32_t          chunk;
    int32_t           status = SystemP_SUCCESS;

    while ((offset < len) && (status == SystemP_SUCCESS))
    {
        chunk = len - offset;
        if (chunk > UDOP_SPI_MAX_CHUNK_BYTES)
        {
            chunk = UDOP_SPI_MAX_CHUNK_BYTES;
        }

        MCSPI_Transaction_init(&trans);
        trans.channel   = gMcspiChCfg.chNum;
        trans.dataSize  = 32U;
        trans.csDisable = TRUE;
        trans.count     = chunk / 4U;
        trans.txBuf     = (void *)&buf[offset];
        /* RX DMA writes each word back only after it has been shifted out, so the
         * packet buffer doubles as the RX sink (no dummy buffer, nothing written
         * to address 0 as with rxBuf = NULL). The packet is rebuilt every frame. */
        trans.rxBuf     = (void *)&buf[offset];
        trans.args      = NULL;

        (void)SemaphoreP_pend(&gSpiDoneSem, SystemP_NO_WAIT);
        status = MCSPI_transfer(gMcspiHandle, &trans);   /* arms TX/RX DMA and returns */
        if (status == SystemP_SUCCESS)
        {
            Udop_busyLow();
            if (SemaphoreP_pend(&gSpiDoneSem, UDOP_SPI_TIMEOUT_MS) != SystemP_SUCCESS)
            {
                (void)MCSPI_transferCancel(gMcspiHandle);
                status = SystemP_FAILURE;
            }
            else if (gSpiDoneStatus != MCSPI_TRANSFER_COMPLETED)
            {
                status = SystemP_FAILURE;
            }
        }
        Udop_busyHigh();

        offset += chunk;
    }

    if (status != SystemP_SUCCESS)
    {
        /* Host did not clock the chunk out in time (or the DMA under/overflowed). The transfer
         * was cancelled. Reset the peripheral so no partial word stays in the shift register
         * (otherwise every following transfer ends a few bits short), then drop any stale
         * MCSPI DMA completion and re-evaluate the TPCC interrupts: a completion that lands
         * while the TCC handlers are unregistered would otherwise block all EDMA interrupts. */
        Udop_mcspiClose();
        (void)Udop_mcspiOpen();
        Udop_edmaIntrKick();
    }
    return status;
}

/**************************************************************************
 ******************************** ISRs ************************************
 **************************************************************************/

/* Final TCC of the chirp copy = last chirp of the frame is in the ADC frame buffer */
static void Udop_frameDoneIsr(Edma_IntrHandle intrHandle, void *args)
{
    gDiagFrameDoneUs = ClockP_getTimeUsec();
    gUdop.framesCaptured++;

    if ((gUdop.stopReq != 0U) ||
        ((gUdop.numFramesReq != 0U) && (gUdop.framesCaptured > gUdop.numFramesReq)))
    {
        return;   /* stopping, or beyond the requested NumOfFrames */
    }
    if (gUdop.busy != 0U)
    {
        gUdop.droppedCnt++;   /* previous packet still being processed or clocked out */
    }
    else
    {
        gUdop.readyFrameNum = gUdop.framesCaptured - 1U;
        gUdop.frameReady    = 1U;
        gUdop.busy          = 1U;
    }
    if ((gUdop.numFramesReq != 0U) && (gUdop.framesCaptured == gUdop.numFramesReq))
    {
        gUdop.autoStopReq = 1U;
    }
    if ((gUdop.frameReady != 0U) || (gUdop.autoStopReq != 0U))
    {
        SemaphoreP_post(&gUdop.frameReadySem);
    }
}

/* A new frame starts overwriting the ADC frame buffer; flag it if the HWA chain still reads it */
static void Udop_frameStartIsr(void *args)
{
    HwiP_clearInt(CSL_APPSS_INTR_FECSS_FRAMETIMER_FRAME_START);
    gUdop.frameStartCnt++;
    if (gUdop.procBusy != 0U)
    {
        gUdop.overrunCnt++;
    }
}

/**************************************************************************
 **************************** Stream task *********************************
 **************************************************************************/

static void Udop_streamTask(void *args)
{
    uint32_t  i;
    uint8_t   haveFrame;
    uintptr_t key;

    while (1)
    {
        SemaphoreP_pend(&gUdop.frameReadySem, SystemP_WAIT_FOREVER);

        /* Take the frame hand-off atomically against Udop_frameDoneIsr() */
        key = HwiP_disable();
        haveFrame = (uint8_t)((gUdop.frameReady != 0U) && (gUdop.stopReq == 0U));
        if ((haveFrame == 0U) && (gUdop.frameReady != 0U))
        {
            gUdop.busy = 0U;                        /* frame handed over, but we are stopping */
        }
        gUdop.frameReady = 0U;
        HwiP_restore(key);

        if (haveFrame == 0U)
        {
            if (gUdop.autoStopReq != 0U)
            {
                gUdop.autoStopReq = 0U;
                (void)Udop_sensorAutoStop();
            }
            continue;
        }

        /* HWA chain, strictly in the frame idle time (the next frame overwrites the ADC buffer) */
        gUdop.procBusy = 1U;
        Diag_latAdd(DIAG_LAT_ISR_TO_PROC, (uint32_t)(ClockP_getTimeUsec() - gDiagFrameDoneUs));
        if (Udop_processFrame((const int16_t *)gUdopAdcBuf, gUdopPkt, gUdop.readyFrameNum) == SystemP_SUCCESS)
        {
            gUdop.framesProcessed++;
            /* Gesture classifier: takes the complex bin before the SPI RX DMA overwrites the packet */
            M1_onFrame(gUdop.readyFrameNum, Udop_cplxLast(), &gUdop.geom);
        }
        gUdop.procBusy = 0U;

        if (gUdop.spiOut != 0U)
        {
            /* Let a CLI message finish first (UART traffic starves the MCSPI DMA) */
            for (i = 0U; (gUdop.cliWriting != 0U) && (i < 25U); i++)
            {
                ClockP_usleep(1000U);
            }

            gUdop.spiBusy = 1U;
            if (Udop_spiSend(gUdopPkt, gUdop.geom.pktBytes) == SystemP_SUCCESS)
            {
                gUdop.framesSent++;
            }
            else
            {
                gUdop.spiErrCnt++;
            }
            gUdop.spiBusy = 0U;
        }
        gUdop.busy    = 0U;

        /* Last requested frame sent: stop now, while the frame timer is still running */
        if (gUdop.autoStopReq != 0U)
        {
            gUdop.autoStopReq = 0U;
            (void)Udop_sensorAutoStop();
        }
    }
}

/**************************************************************************
 ************************ EDMA chirp copy setup ***************************
 **************************************************************************/

static void Udop_setChirpParam(uint32_t paramId, uint32_t linkParamId)
{
    EDMACCPaRAMEntry p;
    uint16_t         aCnt = (uint16_t)gUdop.bytesPerChirp;
    uint16_t         bCnt = (uint16_t)gUdop.chirpsPerFrame;

    EDMACCPaRAMEntry_init(&p);
    p.srcAddr    = (uint32_t)CSL_APP_HWA_ADCBUF_RD_U_BASE;
    p.destAddr   = (uint32_t)SOC_virtToPhy((void *)&gUdopAdcBuf[0]);
    p.aCnt       = aCnt;                 /* one chirp: all RX of this chirp */
    p.bCnt       = bCnt;                 /* one array per CHIRP_AVAIL event (A-sync) */
    p.cCnt       = 1U;
    p.bCntReload = bCnt;
    p.srcBIdx    = 0;
    p.destBIdx   = (int16_t)aCnt;
    p.srcCIdx    = 0;
    p.destCIdx   = 0;
    p.linkAddr   = (uint16_t)(UDOP_EDMA_PARAM_OFFSET + (UDOP_EDMA_PARAM_SIZE * linkParamId));
    /* Final transfer-complete interrupt only (after the last chirp of the frame) */
    p.opt        = EDMA_OPT_TCINTEN_MASK | ((gChirpTcc << EDMA_OPT_TCC_SHIFT) & EDMA_OPT_TCC_MASK);
    EDMASetPaRAM(gEdmaBase, paramId, &p);
}

int32_t Udop_streamArm(void)
{
    if ((gUdop.bytesPerChirp > 0xFFFFU) || (gUdop.chirpsPerFrame > 0xFFFFU) ||
        ((gUdop.geom.pktBytes % 4U) != 0U) || (gUdop.geom.pktBytes > UDOP_PKT_MAX_BYTES))
    {
        CLI_write("Error: frame geometry not supported by the EDMA/SPI setup\r\n");
        return -1;
    }

    EDMADisableTransferRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh, EDMA_TRIG_MODE_EVENT);
    EDMAClrEvtRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh);
    EDMAClrMissEvtRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh);
    EDMAClrIntrRegion(gEdmaBase, gEdmaRegion, gChirpTcc);

    /* Active set and its reload copy (linked to itself) restart on the buffer start every frame */
    Udop_setChirpParam(gChirpLinkParam, gChirpLinkParam);
    Udop_setChirpParam(gChirpParam, gChirpLinkParam);

    gUdop.busy            = 0U;
    gUdop.procBusy        = 0U;
    gUdop.spiBusy         = 0U;
    gUdop.stopReq         = 0U;
    gUdop.frameReady      = 0U;
    gUdop.autoStopReq     = 0U;
    gUdop.frameStartCnt   = 0U;
    gUdop.framesCaptured  = 0U;
    gUdop.framesProcessed = 0U;
    gUdop.framesSent      = 0U;
    gUdop.overrunCnt      = 0U;
    gUdop.droppedCnt      = 0U;
    gUdop.spiErrCnt       = 0U;

    Udop_busyHigh();
    Udop_edmaIntrKick();
    EDMAEnableTransferRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh, EDMA_TRIG_MODE_EVENT);
    return 0;
}

void Udop_streamDisarm(void)
{
    EDMADisableTransferRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh, EDMA_TRIG_MODE_EVENT);
    EDMAClrEvtRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh);
    EDMAClrMissEvtRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh);
}

void Udop_streamInit(void)
{
    EDMA_Handle edma = gEdmaHandle[CONFIG_EDMA1];   /* chirp copy on TPCC_B */
    HwiP_Params hwiPrms;
    int32_t     status;

    /* SPI_BUSY: output, idle high (not ready) */
    gBusyGpioBase = (uint32_t)AddrTranslateP_getLocalAddr(GPIO_SPI_BUSY_BASE_ADDR);
    GPIO_setDirMode(gBusyGpioBase, GPIO_SPI_BUSY_PIN, GPIO_SPI_BUSY_DIR);
    Udop_busyHigh();

    status = SemaphoreP_constructBinary(&gUdop.frameReadySem, 0);
    DebugP_assert(status == SystemP_SUCCESS);
    status = SemaphoreP_constructBinary(&gSpiDoneSem, 0);
    DebugP_assert(status == SystemP_SUCCESS);

    /* MCSPIA pads, clock and driver */
    Pinmux_config(gPinMuxSpiCfg, PINMUX_DOMAIN_ID_MAIN);
    status = SOC_moduleClockEnable(SOC_RcmPeripheralId_APPSS_MCSPIA, 0);
    DebugP_assert(status == SystemP_SUCCESS);
    status = SOC_moduleSetClockFrequency(SOC_RcmPeripheralId_APPSS_MCSPIA, SOC_RcmPeripheralClockSource_FAST_CLK,
                                         UDOP_MCSPI_FCLK_HZ);
    DebugP_assert(status == SystemP_SUCCESS);
    MCSPI_init();
    status = Udop_mcspiOpen();
    DebugP_assert(status == SystemP_SUCCESS);

    /* EDMA chirp copy channel (CHIRP_AVAIL event on TPCC_B) */
    gEdmaBase      = EDMA_getBaseAddr(edma);
    gEdmaRegion    = EDMA_getRegionId(edma);
    gSpiEdmaBase   = EDMA_getBaseAddr(gEdmaHandle[CONFIG_EDMA0]);
    gSpiEdmaRegion = EDMA_getRegionId(gEdmaHandle[CONFIG_EDMA0]);
    status  = EDMA_allocDmaChannel(edma, &gChirpDmaCh);
    status |= EDMA_allocTcc(edma, &gChirpTcc);
    status |= EDMA_allocParam(edma, &gChirpParam);
    status |= EDMA_allocParam(edma, &gChirpLinkParam);
    DebugP_assert(status == SystemP_SUCCESS);
    EDMAConfigureChannelRegion(gEdmaBase, gEdmaRegion, EDMA_CHANNEL_TYPE_DMA, gChirpDmaCh, gChirpTcc, gChirpParam,
                               UDOP_EDMA_QUEUE);
    EDMADisableTransferRegion(gEdmaBase, gEdmaRegion, gChirpDmaCh, EDMA_TRIG_MODE_EVENT);

    gChirpIntrObj.tccNum  = gChirpTcc;
    gChirpIntrObj.cbFxn   = &Udop_frameDoneIsr;
    gChirpIntrObj.appData = NULL;
    status = EDMA_registerIntr(edma, &gChirpIntrObj);
    DebugP_assert(status == SystemP_SUCCESS);

    /* HWA driver + EDMA memory-copy channel of the processing chain (after the fixed chirp channel) */
    status = Udop_hwaInit();
    DebugP_assert(status == SystemP_SUCCESS);

    /* Frame start interrupt (overrun detection only) */
    HwiP_Params_init(&hwiPrms);
    hwiPrms.intNum   = 16U + CSL_APPSS_INTR_FECSS_FRAMETIMER_FRAME_START;
    hwiPrms.callback = Udop_frameStartIsr;
    hwiPrms.args     = NULL;
    status = HwiP_construct(&gFrameStartHwiObj, &hwiPrms);
    DebugP_assert(status == SystemP_SUCCESS);

    gStreamTask = xTaskCreateStatic(Udop_streamTask, "udop_proc", UDOP_STREAM_TASK_STACK_WORDS, NULL,
                                    UDOP_STREAM_TASK_PRI, gStreamTaskStack, &gStreamTaskObj);
    configASSERT(gStreamTask != NULL);
}
