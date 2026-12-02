/*
 * INA228 energy measurement, see ina_meas.h. Register map: TI INA228 datasheet (SBOS938), section 7.6.
 */
#include <string.h>

#include <drivers/i2c.h>
#include <drivers/pinmux.h>
#include <kernel/dpl/SystemP.h>

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"

#include "udop.h"
#include "ina_meas.h"

#define INA228_CONFIG       (0x00U)     /* 16 bit: [15] RST, [14] RSTACC, [4] ADCRANGE */
#define INA228_ADC_CONFIG   (0x01U)     /* 16 bit: MODE[15:12] VBUSCT[11:9] VSHCT[8:6] VTCT[5:3] AVG[2:0] */
#define INA228_SHUNT_CAL    (0x02U)
#define INA228_VBUS         (0x05U)     /* 24 bit, value in [23:4], 195.3125 uV/LSB */
#define INA228_CURRENT      (0x07U)     /* 24 bit, value in [23:4], signed, CURRENT_LSB */
#define INA228_ENERGY       (0x09U)     /* 40 bit unsigned, 16 * 3.2 * CURRENT_LSB J/LSB */
#define INA228_CHARGE       (0x0AU)     /* 40 bit signed, CURRENT_LSB C/LSB */
#define INA228_MANUF_ID     (0x3EU)     /* 0x5449 "TI" */
#define INA228_DEVICE_ID    (0x3FU)     /* [15:4] = 0x228 */

/* continuous bus + shunt (MODE 0xB), VBUSCT = VSHCT = 1052 us (5), VTCT = 50 us (0), AVG = 1 (0) */
#define INA228_ADC_CFG_VAL  ((uint16_t)(0xB000U | (5U << 9) | (5U << 6)))

Ina_Rail gInaRails[INA_NUM_RAILS] =
{
    { 0x40U, "1.8V",    1.8f, 40.0f, 1.0e-6f, 0U, 0U, 0 },
    { 0x41U, "1.2V",    1.2f, 40.0f, 1.0e-6f, 0U, 0U, 0 },
    { 0x44U, "1.2V_RF", 1.2f, 20.0f, 2.0e-6f, 0U, 0U, 0 },
    /* U7, VCC_3V3 (SWRU620C Table 2-4). Not in the SDK SysConfig: address 0 = taken from the I2C scan (the first
     * INA228 at an address not listed above). Shunt value ASSUMED 40 mOhm until checked in the schematic. */
    { 0x00U, "3.3V",    3.3f, 40.0f, 1.0e-6f, 0U, 0U, 0 },
};

uint8_t  gInaScanAddr[16];
uint32_t gInaScanId[16];
uint32_t gInaScanCount;

static I2C_Handle gInaI2c;

/* PAD_AG / PAD_AH are shared on this EVM: I2C0 SCL/SDA (mode 2) or MCSPIA CLK/CS0 to the FTDI (mode 0), which
 * the radar stream (udop_stream.c) selects at start-up. The SDK mmwave_demo likewise skips the INA reads while
 * SPI streaming is on. So: switch the two pads to I2C for each access and back to SPI afterwards, and refuse
 * while the SPI output is enabled (udopSpi 1). */
static Pinmux_PerCfg_t gInaPinsI2c[] =
{
    { PIN_PAD_AG, (PIN_MODE(2) | PIN_PULL_DISABLE) },   /* I2C_SCL */
    { PIN_PAD_AH, (PIN_MODE(2) | PIN_PULL_DISABLE) },   /* I2C_SDA */
    { PINMUX_END, PINMUX_END }
};
static Pinmux_PerCfg_t gInaPinsSpi[] =
{
    { PIN_PAD_AG, (PIN_MODE(0) | PIN_PULL_DISABLE) },   /* MCSPIA_CLK */
    { PIN_PAD_AH, (PIN_MODE(0) | PIN_PULL_DISABLE) },   /* MCSPIA_CS0 */
    { PINMUX_END, PINMUX_END }
};

static int32_t ina_claim(void)
{
    if (gUdop.spiOut != 0U)
    {
        return -1;
    }
    Pinmux_config(gInaPinsI2c, PINMUX_DOMAIN_ID_MAIN);
    return 0;
}

static void ina_release(void)
{
    Pinmux_config(gInaPinsSpi, PINMUX_DOMAIN_ID_MAIN);
}

volatile int32_t gInaLastI2cStatus;      /* I2C_Transaction.status of the last failed transfer (I2C_STS_xxx) */

static int32_t ina_xfer(I2C_Transaction *t)
{
    int32_t rc = I2C_transfer(gInaI2c, t);
    if (rc != SystemP_SUCCESS)
    {
        gInaLastI2cStatus = rc;                 /* I2C_transfer returns the I2C_STS_xxx code */
        return -1;
    }
    return 0;
}

static int32_t ina_read(uint8_t addr, uint8_t reg, uint8_t *buf, uint32_t n)
{
    I2C_Transaction t;
    uint8_t         r = reg;

    I2C_Transaction_init(&t);
    t.targetAddress = addr;
    t.writeBuf      = &r;
    t.writeCount    = 1U;
    t.readBuf       = NULL;
    t.readCount     = 0U;
    if (ina_xfer(&t) != 0)
    {
        return -1;
    }
    I2C_Transaction_init(&t);
    t.targetAddress = addr;
    t.writeBuf      = NULL;
    t.writeCount    = 0U;
    t.readBuf       = buf;
    t.readCount     = n;
    return ina_xfer(&t);
}

int32_t Ina_reopen(uint32_t slow)
{
    I2C_Params prm;

    if (gI2cHandle[CONFIG_I2C0] != NULL)
    {
        I2C_close(gI2cHandle[CONFIG_I2C0]);
    }
    I2C_Params_init(&prm);
    prm.transferMode = I2C_MODE_BLOCKING;
    prm.bitRate      = (slow != 0U) ? I2C_100KHZ : I2C_400KHZ;
    gI2cHandle[CONFIG_I2C0] = I2C_open(CONFIG_I2C0, &prm);
    return (gI2cHandle[CONFIG_I2C0] != NULL) ? 0 : -1;
}

static int32_t ina_write16(uint8_t addr, uint8_t reg, uint16_t v)
{
    I2C_Transaction t;
    uint8_t         b[3] = { reg, (uint8_t)(v >> 8), (uint8_t)v };

    I2C_Transaction_init(&t);
    t.targetAddress = addr;
    t.writeBuf      = b;
    t.writeCount    = 3U;
    t.readBuf       = NULL;
    t.readCount     = 0U;
    return ina_xfer(&t);
}

static uint64_t be_u(const uint8_t *b, uint32_t n)
{
    uint64_t v = 0U;
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        v = (v << 8) | b[i];
    }
    return v;
}

uint32_t Ina_init(void)
{
    uint32_t i, found = 0U;
    uint8_t  b[2];

    gInaI2c = gI2cHandle[CONFIG_I2C0];
    for (i = 0U; i < INA_NUM_RAILS; i++)
    {
        gInaRails[i].present = 0U;
        gInaRails[i].idRaw   = 0U;
        gInaRails[i].err     = 0;
    }
    if ((gInaI2c == NULL) || (ina_claim() != 0))
    {
        for (i = 0U; i < INA_NUM_RAILS; i++)
        {
            gInaRails[i].err = (gInaI2c == NULL) ? -9 : -8;     /* no I2C handle / SPI output on */
        }
        return 0U;
    }
    /* scan 0x40..0x4F (INA228 address range): record every device that answers, give the unassigned rail
     * the first INA228 found at an address not in the table */
    gInaScanCount = 0U;
    gInaLastI2cStatus = 0;
    for (i = 0x40U; i <= 0x4FU; i++)
    {
        uint32_t k, known = 0U, id;
        if (ina_read((uint8_t)i, INA228_MANUF_ID, b, 2U) != 0)
        {
            continue;
        }
        id = (uint32_t)be_u(b, 2U) << 16;
        if (ina_read((uint8_t)i, INA228_DEVICE_ID, b, 2U) == 0)
        {
            id |= (uint32_t)be_u(b, 2U);
        }
        gInaScanAddr[gInaScanCount] = (uint8_t)i;
        gInaScanId[gInaScanCount]   = id;
        gInaScanCount++;
        for (k = 0U; k < INA_NUM_RAILS; k++)
        {
            known |= (gInaRails[k].addr == i) ? 1U : 0U;
        }
        if ((known == 0U) && ((id >> 16) == 0x5449U) && (((id & 0xFFFFU) >> 4) == 0x228U))
        {
            for (k = 0U; k < INA_NUM_RAILS; k++)
            {
                if (gInaRails[k].addr == 0U)
                {
                    gInaRails[k].addr = (uint8_t)i;
                    break;
                }
            }
        }
    }
    for (i = 0U; i < INA_NUM_RAILS; i++)
    {
        Ina_Rail *r = &gInaRails[i];
        uint16_t  cal;
        uint32_t  manuf, dev;
        int32_t   rc;

        if (r->addr == 0U)
        {
            r->err = -5;                                         /* no unassigned INA228 found by the scan */
            continue;
        }
        rc = ina_read(r->addr, INA228_MANUF_ID, b, 2U);
        if (rc != 0)
        {
            rc = ina_read(r->addr, INA228_MANUF_ID, b, 2U);     /* one retry: first access after the re-mux */
        }
        if (rc != 0)
        {
            r->err = -1;                                         /* transfer failed: see gInaLastI2cStatus */
            continue;
        }
        manuf = (uint32_t)be_u(b, 2U);
        if (ina_read(r->addr, INA228_DEVICE_ID, b, 2U) != 0)
        {
            r->err = -2;
            continue;
        }
        dev      = (uint32_t)be_u(b, 2U);
        r->idRaw = (manuf << 16) | dev;
        if ((manuf != 0x5449U) || ((dev >> 4) != 0x228U))
        {
            r->err = -3;                                         /* answers, but is not an INA228 */
            continue;
        }
        /* SHUNT_CAL = 13107.2e6 * CURRENT_LSB * R_SHUNT (ADCRANGE = 0) */
        cal = (uint16_t)((13107.2e6f * r->currentLsb * (r->shuntMohm * 1.0e-3f)) + 0.5f);
        if ((ina_write16(r->addr, INA228_CONFIG, 0x0000U) != 0) ||
            (ina_write16(r->addr, INA228_ADC_CONFIG, INA228_ADC_CFG_VAL) != 0) ||
            (ina_write16(r->addr, INA228_SHUNT_CAL, cal) != 0))
        {
            r->err = -4;
            continue;
        }
        r->present = 1U;
        found++;
    }
    ina_release();
    return found;
}

int32_t Ina_resetAcc(void)
{
    uint32_t i;
    int32_t  rc = 0;

    if (ina_claim() != 0)
    {
        return -1;
    }
    for (i = 0U; i < INA_NUM_RAILS; i++)
    {
        if (gInaRails[i].present != 0U)
        {
            rc |= ina_write16(gInaRails[i].addr, INA228_CONFIG, (uint16_t)(1U << 14));     /* RSTACC */
        }
    }
    ina_release();
    return rc;
}

int32_t Ina_readAcc(Ina_Acc *acc)
{
    uint32_t i;
    uint8_t  b[5];
    int32_t  rc = 0;

    memset(acc, 0, sizeof(*acc));
    if (ina_claim() != 0)
    {
        return -1;
    }
    for (i = 0U; i < INA_NUM_RAILS; i++)
    {
        const Ina_Rail *r = &gInaRails[i];
        int64_t         q;

        if (r->present == 0U)
        {
            continue;
        }
        if (ina_read(r->addr, INA228_CHARGE, b, 5U) == 0)
        {
            q = (int64_t)(be_u(b, 5U) << 24) >> 24;                 /* sign-extend 40 bit */
            acc->charge[i] = (double)q * (double)r->currentLsb;
        }
        else
        {
            rc = -1;
        }
        if (ina_read(r->addr, INA228_ENERGY, b, 5U) == 0)
        {
            acc->energy[i] = (double)be_u(b, 5U) * 16.0 * 3.2 * (double)r->currentLsb;
        }
        else
        {
            rc = -1;
        }
        if (ina_read(r->addr, INA228_VBUS, b, 3U) == 0)
        {
            acc->vbus[i] = (float)(be_u(b, 3U) >> 4) * 195.3125e-6f;
        }
        else
        {
            rc = -1;
        }
    }
    ina_release();
    return rc;
}

int32_t Ina_readNow(uint32_t rail, float *amp, float *vbus)
{
    const Ina_Rail *r;
    uint8_t         b[3];
    int32_t         v, rc = -1;

    if ((rail >= INA_NUM_RAILS) || (gInaRails[rail].present == 0U) || (ina_claim() != 0))
    {
        return -1;
    }
    r = &gInaRails[rail];
    if (ina_read(r->addr, INA228_CURRENT, b, 3U) == 0)
    {
        v    = (int32_t)((uint32_t)be_u(b, 3U) << 8) >> 12;            /* signed 20 bit in [23:4] */
        *amp = (float)v * r->currentLsb;
        if (ina_read(r->addr, INA228_VBUS, b, 3U) == 0)
        {
            *vbus = (float)(be_u(b, 3U) >> 4) * 195.3125e-6f;
            rc    = 0;
        }
    }
    ina_release();
    return rc;
}
