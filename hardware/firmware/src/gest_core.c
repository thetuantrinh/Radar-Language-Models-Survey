/*
 * Gesture classifier front end (portable C, see gest_core.h).
 */
#include <math.h>
#include <string.h>

#include "gest_core.h"

/* M1 firmware: the model output is an embedding, label names come from the bank (m1_core.h) */

/* virtual antenna of each (re, im) channel pair (gest_cfg.h) */
static const uint8_t gGestAnt[] = GEST_ANTENNAS_CFG;
_Static_assert(sizeof(gGestAnt) == GEST_NANT, "GEST_ANTENNAS_CFG needs one virtual antenna per (re, im) channel pair");

uint32_t Gest_dopplerStart(uint32_t n)
{
    int32_t k0 = GEST_DOPPLER_START_CFG;

    if (k0 < 0)
    {
        k0 = (int32_t)(n / 2U) - (int32_t)(GEST_BINS / 2U);     /* centred: 64 bins -> 12..51 */
    }
    return (uint32_t)k0;
}

void Gest_ringReset(Gest_Ring *r)
{
    r->head  = 0U;
    r->count = 0U;
}

int32_t Gest_ringPush(Gest_Ring *r, const float *cplx, uint32_t n, uint32_t numTx, uint32_t numRx)
{
    uint32_t a, k, k0;

    if ((numTx == 0U) || (numRx == 0U))
    {
        return -1;
    }
    k0 = Gest_dopplerStart(n);
    if ((k0 + GEST_BINS) > n)
    {
        return -1;                                  /* the profile has too few Doppler bins */
    }
    for (a = 0U; a < GEST_NANT; a++)
    {
        uint32_t tx = gGestAnt[a] / numRx, rx = gGestAnt[a] % numRx;
        float   *re = r->x[r->head][2U * a];
        float   *im = r->x[r->head][(2U * a) + 1U];
        if (tx >= numTx)
        {
            return -1;                              /* antenna of TX1 with MIMO off */
        }
        for (k = 0U; k < GEST_BINS; k++)
        {
            /* [doppler][tx][rx][re, im] */
            const float *c = &cplx[((((k0 + k) * numTx) + tx) * numRx + rx) * 2U];
            re[k] = c[0];
            im[k] = c[1];
        }
    }
    r->head = (r->head + 1U) % GEST_WIN;
    if (r->count < GEST_WIN)
    {
        r->count++;
    }
    return 0;
}

void Gest_ringWindow(const Gest_Ring *r, float *in)
{
    uint32_t c, t, slot;

    for (t = 0U; t < GEST_WIN; t++)
    {
        slot = (r->head + t) % GEST_WIN;            /* head = oldest frame of a full ring */
        for (c = 0U; c < GEST_NCH; c++)
        {
            memcpy(&in[((c * GEST_WIN) + t) * GEST_BINS], r->x[slot][c], GEST_BINS * sizeof(float));
        }
    }
}

/* k-th smallest of a[0..n-1] (Wirth / Hoare partition; equal keys split evenly, so many equal values
 * stay linear). Afterwards a[0..k-1] <= a[k] <= a[k+1..n-1]. */
static float Gest_select(float *a, uint32_t n, uint32_t k)
{
    int32_t lo = 0, hi = (int32_t)n - 1, kk = (int32_t)k;

    while (lo < hi)
    {
        float   x = a[kk];
        int32_t i = lo, j = hi;
        do
        {
            while (a[i] < x)
            {
                i++;
            }
            while (x < a[j])
            {
                j--;
            }
            if (i <= j)
            {
                float t = a[i];
                a[i] = a[j];
                a[j] = t;
                i++;
                j--;
            }
        } while (i <= j);
        if (j < kk)
        {
            lo = i;
        }
        if (kk < i)
        {
            hi = j;
        }
    }
    return a[k];
}

uint32_t Gest_preprocess(float *in, float gateDb, float scale, float *work, float *medianPow)
{
    float   *pw = &work[GEST_CELLS];
    float    med, thr, hiMin;
    uint32_t i, a, c, kept = 0U;

    if (gateDb < 0.0f)                              /* gate off: scale only, every cell kept */
    {
        for (i = 0U; i < (GEST_NCH * GEST_CELLS); i++)
        {
            in[i] *= scale;
        }
        if (medianPow != NULL)
        {
            *medianPow = 0.0f;
        }
        return GEST_CELLS;
    }

    /* antenna-mean power of every (frame, bin) cell */
    for (i = 0U; i < GEST_CELLS; i++)
    {
        float s = 0.0f;
        for (a = 0U; a < GEST_NANT; a++)
        {
            float re = in[((2U * a) * GEST_CELLS) + i];
            float im = in[((2U * a + 1U) * GEST_CELLS) + i];
            s += (re * re) + (im * im);
        }
        pw[i]   = s / (float)GEST_NANT;
        work[i] = pw[i];
    }

    /* median of the 800 cells (even count: mean of the two middle values, as numpy.median) */
    med = Gest_select(work, GEST_CELLS, (GEST_CELLS / 2U) - 1U);
    hiMin = work[GEST_CELLS / 2U];
    for (i = (GEST_CELLS / 2U) + 1U; i < GEST_CELLS; i++)
    {
        if (work[i] < hiMin)
        {
            hiMin = work[i];
        }
    }
    med = (med + hiMin) * 0.5f;
    thr = med * powf(10.0f, gateDb / 10.0f);

    for (i = 0U; i < GEST_CELLS; i++)
    {
        uint8_t keep = (uint8_t)(pw[i] > thr);
        kept += keep;
        for (c = 0U; c < GEST_NCH; c++)
        {
            float *v = &in[(c * GEST_CELLS) + i];
            *v = (keep != 0U) ? (*v * scale) : 0.0f;
        }
    }
    if (medianPow != NULL)
    {
        *medianPow = med;
    }
    return kept;
}
