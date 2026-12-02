/*
 * M1 core, see m1_core.h. Portable C99.
 */
#include <math.h>
#include <string.h>

#include "m1_core.h"

static void m1_normalize(float *v, uint32_t n)
{
    float    s = 0.0f;
    uint32_t i;

    for (i = 0U; i < n; i++)
    {
        s += v[i] * v[i];
    }
    s = sqrtf(s);
    if (s > 0.0f)
    {
        for (i = 0U; i < n; i++)
        {
            v[i] /= s;
        }
    }
}

int32_t M1_bankSet(M1_Bank *b, uint32_t idx, const char *name, float scale, const int8_t *q)
{
    uint32_t i;
    float    s = 0.0f;

    if ((idx >= M1_BANK_MAX) || (name == NULL) || (q == NULL) || !(scale > 0.0f))
    {
        return -1;
    }
    for (i = 0U; i < M1_DIM; i++)
    {
        b->v[idx][i] = scale * (float)q[i];
        s += b->v[idx][i] * b->v[idx][i];
    }
    if (!(s > 0.0f))
    {
        return -1;
    }
    m1_normalize(b->v[idx], M1_DIM);
    strncpy(b->name[idx], name, M1_NAME_LEN - 1U);
    b->name[idx][M1_NAME_LEN - 1U] = '\0';
    if (b->used[idx] == 0U)
    {
        b->used[idx] = 1U;
        b->count++;
    }
    return 0;
}

int32_t M1_bankDel(M1_Bank *b, uint32_t idx)
{
    if ((idx >= M1_BANK_MAX) || (b->used[idx] == 0U))
    {
        return -1;
    }
    b->used[idx] = 0U;
    b->count--;
    return 0;
}

void M1_bankInit(M1_Bank *b)
{
    uint32_t k;

    memset(b, 0, sizeof(*b));
    for (k = 0U; k < M1_BANK_BUILTIN; k++)
    {
        (void)M1_bankSet(b, k, gM1BankNames[k], gM1BankScale[k], gM1BankQ[k]);
    }
}

float M1_embed(const int8_t *outQ, float *z)
{
    float    s = 0.0f;
    uint32_t i;

    for (i = 0U; i < M1_DIM; i++)
    {
        z[i] = MODEL_OUT_SCALE * (float)((int32_t)outQ[i] - (int32_t)MODEL_OUT_ZP);
        s += z[i] * z[i];
    }
    s = sqrtf(s);
    if (s > 0.0f)
    {
        for (i = 0U; i < M1_DIM; i++)
        {
            z[i] /= s;
        }
    }
    return s;
}

void M1_match(const M1_Bank *b, const float *z, float *sims, M1_Result *r)
{
    uint32_t k, i;
    float    sum = 0.0f;

    r->best   = -1;
    r->second = -1;
    r->cos    = -2.0f;
    r->cos2   = -2.0f;
    r->prob   = 0.0f;
    for (k = 0U; k < M1_BANK_MAX; k++)
    {
        float s = -2.0f;
        if (b->used[k] != 0U)
        {
            s = 0.0f;
            for (i = 0U; i < M1_DIM; i++)
            {
                s += z[i] * b->v[k][i];
            }
            if (s > r->cos)
            {
                r->second = r->best;
                r->cos2   = r->cos;
                r->best   = (int32_t)k;
                r->cos    = s;
            }
            else if (s > r->cos2)
            {
                r->second = (int32_t)k;
                r->cos2   = s;
            }
        }
        sims[k] = s;
    }
    if (r->best < 0)
    {
        return;
    }
    for (k = 0U; k < M1_BANK_MAX; k++)
    {
        if (b->used[k] != 0U)
        {
            sum += expf(M1_LOGIT_SCALE * (sims[k] - r->cos));
        }
    }
    r->prob = 1.0f / sum;
}

static int32_t m1_hexval(char c)
{
    if ((c >= '0') && (c <= '9'))
    {
        return c - '0';
    }
    if ((c >= 'a') && (c <= 'f'))
    {
        return c - 'a' + 10;
    }
    if ((c >= 'A') && (c <= 'F'))
    {
        return c - 'A' + 10;
    }
    return -1;
}

int32_t M1_parseHexRow(const char *hex, int8_t *q)
{
    uint32_t i;

    if ((hex == NULL) || (strlen(hex) != (2U * M1_DIM)))
    {
        return -1;
    }
    for (i = 0U; i < M1_DIM; i++)
    {
        int32_t hi = m1_hexval(hex[2U * i]), lo = m1_hexval(hex[(2U * i) + 1U]);
        if ((hi < 0) || (lo < 0))
        {
            return -1;
        }
        q[i] = (int8_t)(uint8_t)((hi << 4) | lo);
    }
    return 0;
}
