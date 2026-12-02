/*
 * Gesture classifier front end: micro-Doppler history -> model input.
 * Portable C (no SDK / RTOS): the same file is compiled on the PC by test/run_gest_host_test.py.
 *
 * Model input [C][H][W] float, NCHW (model.h), parameters in gest_cfg.h:
 *   channel  re, im of virtual antenna GEST_ANTENNAS_CFG[0], then re, im of [1], ...   (C = 2 x antennas)
 *   time     H frames, oldest first
 *   Doppler  W bins of the fftshifted Doppler FFT, from GEST_DOPPLER_START_CFG (-1: centred on 0 m/s)
 *   value    complex Doppler FFT of the selected range bin in raw HWA units x GEST_SCALE_CFG (float32)
 *   gate     cells whose antenna-mean power |x|^2 <= median(power of the H x W window) x 10^(gate_dB/10)
 *            are zeroed (all channels)
 *   window   H frames, a prediction every GEST_HOP_CFG frames
 * Example (model_robust_6ch.pt, test_new_ds_bin/meta.json): [6][20][40], TX0-RX0..2, bins 12..51 of 64,
 * scale 0.0225970, gate 10 dB, hop 2.
 */
#ifndef GEST_CORE_H
#define GEST_CORE_H

#include <stdint.h>

#include "model.h"
#include "gest_cfg.h"

#define GEST_WIN                (MODEL_IN_H)            /* frames per window */
#define GEST_BINS               (MODEL_IN_W)            /* Doppler bins per frame */
#define GEST_NCH                (MODEL_IN_C)            /* channels = antennas x (re, im) */
#define GEST_NANT               (MODEL_IN_C / 2)        /* virtual antennas */
#define GEST_CELLS              (GEST_WIN * GEST_BINS)

#define GEST_SCALE              GEST_SCALE_CFG
#define GEST_GATE_DB_DEFAULT    ((float)GEST_GATE_DB_CFG)
#define GEST_HOP_DEFAULT        ((uint8_t)GEST_HOP_CFG)
#define GEST_TRAIN_DOPPLER_BINS (64U)                   /* profile of the training recordings */
#define GEST_TRAIN_RANGE_BIN    ((uint32_t)GEST_RANGE_BIN_CFG)


/* History of the last GEST_WIN frames, raw HWA units, [frame slot][channel][bin] */
typedef struct Gest_Ring_t
{
    float    x[GEST_WIN][GEST_NCH][GEST_BINS];
    uint32_t head;          /* slot the next frame goes to (= oldest frame once the ring is full) */
    uint32_t count;         /* frames in the ring, saturates at GEST_WIN */
} Gest_Ring;

void Gest_ringReset(Gest_Ring *r);

/* First Doppler bin (fftshifted) of the model window for a profile with n Doppler bins */
uint32_t Gest_dopplerStart(uint32_t n);

/* Append one frame. cplx = complex block of the frame as in the SPI packet (outputMode 2/4):
 * float [n][numTx][numRx][re, im], fftshifted (index n/2 = 0 m/s). Takes the GEST_ANTENNAS_CFG antennas,
 * GEST_BINS bins from Gest_dopplerStart(n). Returns 0, or -1 if the profile cannot feed the model
 * (too few Doppler bins, or an antenna of a TX that does not exist). */
int32_t Gest_ringPush(Gest_Ring *r, const float *cplx, uint32_t n, uint32_t numTx, uint32_t numRx);

/* Model layout [C][H][W] of the ring (oldest frame first), raw units. Needs a full ring. */
void Gest_ringWindow(const Gest_Ring *r, float *in);

/* In place: noise gate + scale (see top); gateDb < 0 = no gate (scale only). work = 2 x GEST_CELLS floats of scratch.
 * Returns the number of cells kept; *medianPow = median antenna-mean power (raw units^2). */
uint32_t Gest_preprocess(float *in, float gateDb, float scale, float *work, float *medianPow);

#endif /* GEST_CORE_H */
