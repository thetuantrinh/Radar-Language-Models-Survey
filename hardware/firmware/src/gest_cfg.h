/*
 * Encoder input configuration: how the micro-Doppler of the HWA chain becomes the model input (M1 firmware:
 * identical to the deployed gesture model, so the same windows feed both). Class names are not used here:
 * the M1 labels live in model/m1_bank.h.
 * Must match the preprocessing of the training data. mmWave TinyRadar Studio (Model Deploy, real-time
 * application) writes this file for each model; the values below are those of model_robust_6ch.pt
 * (C:\ti\test_real_record\test_new_ds_bin\meta.json).
 */
#ifndef GEST_CFG_H
#define GEST_CFG_H

/* value = raw HWA complex (re / im) x scale, float32 */
#define GEST_SCALE_CFG          (0.02259695207750475f)
/* cells whose antenna-mean power <= window median x 10^(gate/10) are zeroed; -1 = no gate (plain number: also used as text) */
#define GEST_GATE_DB_CFG        10.0
/* a prediction every <hop> frames once the window is full */
#define GEST_HOP_CFG            2
/* range bin of the micro-Doppler at power-up (training recordings) */
#define GEST_RANGE_BIN_CFG      7
/* first Doppler bin (fftshifted, index N/2 = 0 m/s) of the model window; -1 = centred on 0 m/s */
#define GEST_DOPPLER_START_CFG  (-1)
/* virtual antenna of each (re, im) channel pair of the model input: va = tx x numRx + rx */
#define GEST_ANTENNAS_CFG       { 0, 1, 2 }
/* class names, model output order */
#define GEST_CLASS_NAMES_CFG    "no-ges", "counter-clockwise", "clockwise", "push_up", "push_down", \
                                "zoom-in", "zoom-out", "left", "right", "none-ges"
/* micro-Doppler column on the UART ("UDOP" lines) every N frames at power-up, 0 = off (udopUart <N>) */
#define GEST_UDOP_UART_CFG      1

#endif /* GEST_CFG_H */
