/**
 * @file reverb.c
 * @brief Implementacion del reverb tipo peine (comb). Ver reverb.h.
 */

#pragma GCC optimize ("O2")   /* a 16 MHz el efecto no debe compilarse en -O0 */

#include "reverb.h"

void reverb_init(reverb_t *r, uint32_t fs_hz, uint32_t delay_ms, float g)
{
    uint32_t d = (fs_hz * delay_ms) / 1000u;

    if (d < 1u)                 { d = 1u; }
    if (d > REVERB_MAX_DELAY)   { d = REVERB_MAX_DELAY; }
    if (g < 0.0f)               { g = 0.0f; }
    if (g > REVERB_MAX_G)       { g = REVERB_MAX_G; }

    r->delay    = d;
    r->g        = g;
    r->out_gain = 1.0f - g;
    r->idx      = 0u;

    for (uint32_t i = 0u; i < REVERB_MAX_DELAY; i++)
    {
        r->buf[i] = 0.0f;
    }
}

void reverb_set_output_gain(reverb_t *r, float gain)
{
    r->out_gain = gain;
}

float reverb_process(reverb_t *r, float x)
{
    float y = x + r->g * r->buf[r->idx];   /* y[n] = x[n] + g*y[n-D] */

    r->buf[r->idx] = y;
    r->idx++;
    if (r->idx >= r->delay)
    {
        r->idx = 0u;
    }
    return y * r->out_gain;
}

uint16_t reverb_process_adc12(reverb_t *r, uint16_t adc12)
{
    float x = ((float)adc12 - (float)REVERB_ADC_MID) * (1.0f / 2048.0f);
    float y = reverb_process(r, x) * 2048.0f + (float)REVERB_ADC_MID;

    if (y < 0.0f)      { y = 0.0f; }
    if (y > 4095.0f)   { y = 4095.0f; }
    return (uint16_t)y;
}