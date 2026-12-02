/*
 * M1 (contrastive radar-text matching) core: int8 encoder output -> normalized embedding -> cosine
 * similarity against a label bank of text embeddings that were computed OFFLINE (python/text_bank.py).
 * Portable C (no SDK / RTOS): also compiled on the PC by test/run_m1_host_test.py.
 *
 *   z     = dequantize(encoder int8 output [M1_DIM]) / ||.||
 *   s_k   = <z, b_k>                     b_k = label k of the bank, unit norm
 *   p_k   = softmax(M1_LOGIT_SCALE * s)  (over the labels in use)
 *
 * The bank starts with the M1_BANK_BUILTIN labels of model/m1_bank.h and can be changed at run time
 * (M1_bankSet): adding a label costs M1_DIM floats of RAM and no retraining, i.e. "fixed-vocabulary
 * matching, extensible offline" (manuscript Sec. IV-E). Running a text encoder on the device
 * ("online" open vocabulary) is not possible here: see hardware/README.md, experiment E3.
 */
#ifndef M1_CORE_H
#define M1_CORE_H

#include <stdint.h>

#include "model.h"
#include "m1_bank.h"

#define M1_DIM              (MODEL_OUT_SIZE)    /* joint-space dimension = encoder output size */
#define M1_BANK_MAX         (32U)               /* labels the bank can hold */
#define M1_NAME_LEN         (24U)

_Static_assert(M1_BANK_DIM == M1_DIM, "m1_bank.h and model.h come from different exports");
_Static_assert(M1_BANK_BUILTIN <= M1_BANK_MAX, "built-in bank larger than M1_BANK_MAX");

typedef struct M1_Bank_t
{
    float    v[M1_BANK_MAX][M1_DIM];            /* unit-norm label embeddings */
    char     name[M1_BANK_MAX][M1_NAME_LEN];
    uint8_t  used[M1_BANK_MAX];
    uint32_t count;                             /* labels in use */
} M1_Bank;

typedef struct M1_Result_t
{
    int32_t  best;                              /* label index, -1 if the bank is empty */
    float    cos;                               /* cosine similarity of the best label */
    float    prob;                              /* softmax probability of the best label */
    int32_t  second;
    float    cos2;
} M1_Result;

/* Built-in labels of m1_bank.h (dequantized, normalized) */
void    M1_bankInit(M1_Bank *b);
/* Set label idx from an int8 row q[M1_DIM] x scale (as m1_bank.h and the host tool m1_label.py write it).
 * Returns 0, or -1 for a bad index / zero vector. */
int32_t M1_bankSet(M1_Bank *b, uint32_t idx, const char *name, float scale, const int8_t *q);
int32_t M1_bankDel(M1_Bank *b, uint32_t idx);

/* int8 encoder output -> unit-norm float embedding; returns the norm before normalization */
float   M1_embed(const int8_t *outQ, float *z);
/* Cosine similarity of z to every label in use (sims[k] = -2 for unused labels) + softmax of the best */
void    M1_match(const M1_Bank *b, const float *z, float *sims, M1_Result *r);

/* Parse 2*M1_DIM hex characters into int8 (two's complement bytes). Returns 0 or -1. */
int32_t M1_parseHexRow(const char *hex, int8_t *q);

#endif /* M1_CORE_H */
