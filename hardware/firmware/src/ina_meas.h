/*
 * Energy measurement with the INA228 current monitors of the IWRL6432AOPEVM (I2C0, PAD_AG/PAD_AH).
 *
 * Each INA228 integrates its shunt current in hardware (CHARGE register, 40 bit) and, where its VBUS
 * pin sees the rail, the power (ENERGY register). Reading the accumulators before and after a run of
 * known length gives charge and energy per rail with no sampling gaps; nothing is read during the run.
 *
 * PAD_AG/PAD_AH are shared with the MCSPIA link to the FTDI: every access re-muxes them to I2C and back,
 * and is refused while udopSpi 1 (ina_meas.c).
 *
 * EVM: S1.6 must be OFF (I2C); S1.6 ON routes the pads to the FTDI SPI and no INA228 answers (SWRU620C
 * Table 2-2). Four INA228 (Table 2-4): U6 REG_1V8, U7 VCC_3V3, U8 REG_1V2, U25 REG_RF_1V2.
 *
 * Rail table (address, rail, nominal voltage, shunt) = the SysConfig INA instances of the SDK
 * mmwave_demo for xwrL64xx-aop, plus the 3.3 V rail found by an I2C scan. VERIFY IT against the EVM schematic before quoting results
 * (hardware/README.md; energy was not measured for the paper); inaStatus prints what each device reports.
 */
#ifndef INA_MEAS_H
#define INA_MEAS_H

#include <stdint.h>

#define INA_NUM_RAILS   (4U)

typedef struct Ina_Rail_t
{
    uint8_t     addr;           /* 7-bit I2C address */
    const char *name;
    float       vNom;           /* nominal rail voltage (V), used for E = Q * V */
    float       shuntMohm;      /* shunt resistor (mOhm) */
    float       currentLsb;     /* A per LSB (SHUNT_CAL is derived from it) */
    uint8_t     present;        /* manufacturer/device ID read back correctly */
    uint32_t    idRaw;          /* MANUFACTURER_ID << 16 | DEVICE_ID as read (diagnostic) */
    int32_t     err;            /* 0, -1 no ACK, -2 ID read failed, -3 not an INA228, -4 config write failed,
                                   -5 not found by the scan, -8 SPI output on (pads in SPI use), -9 no I2C handle */
} Ina_Rail;

typedef struct Ina_Acc_t
{
    double charge[INA_NUM_RAILS];   /* C   */
    double energy[INA_NUM_RAILS];   /* J, from the ENERGY register (valid only if VBUS sees the rail) */
    float  vbus[INA_NUM_RAILS];     /* V, last conversion */
} Ina_Acc;

extern Ina_Rail gInaRails[INA_NUM_RAILS];
/* devices that answered the 0x40..0x4F scan of the last Ina_init (address, MANUFACTURER_ID << 16 | DEVICE_ID) */
extern uint8_t  gInaScanAddr[16];
extern uint32_t gInaScanId[16];
extern uint32_t gInaScanCount;
extern volatile int32_t gInaLastI2cStatus;   /* I2C_STS_xxx of the last failed transfer */
/* close and reopen I2C0 at 400 kHz (slow = 0) or 100 kHz (slow = 1) */
int32_t Ina_reopen(uint32_t slow);

/* Open I2C0 (SysConfig CONFIG_I2C0), check IDs, configure continuous shunt+bus conversion
 * (1052 us each, no averaging) and the calibration. Returns the number of rails found. */
uint32_t Ina_init(void);
/* Clear the CHARGE and ENERGY accumulators of every rail found */
int32_t  Ina_resetAcc(void);
/* Read CHARGE, ENERGY and VBUS of every rail found */
int32_t  Ina_readAcc(Ina_Acc *acc);
/* Instantaneous current (A) and VBUS (V) of one rail */
int32_t  Ina_readNow(uint32_t rail, float *amp, float *vbus);

#endif /* INA_MEAS_H */
