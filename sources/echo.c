#pragma GCC optimize ("O2")   /* a 16 MHz el efecto no debe compilarse en -O0 */

#include "echo.h"
#include <stdint.h>

void echo_init(echo_t *e, uint32_t fs_hz, uint32_t delay_ms, float a, float fb)
{
    uint32_t d = (fs_hz * delay_ms) / 1000u;

    if (d < 1u)               { d = 1u; }
    if (d > ECHO_MAX_DELAY)   { d = ECHO_MAX_DELAY; }
    if (a < 0.0f)             { a = 0.0f; }
    if (a > 1.0f)             { a = 1.0f; }
    if (fb < 0.0f)            { fb = 0.0f; }
    if (fb > ECHO_MAX_FB)     { fb = ECHO_MAX_FB; }

    e->delay = d;
    e->idx   = 0u;
    e->a     = a;
    e->fb    = fb;
    /* peor caso de amplitud: 1 + a/(1-fb); se divide para no saturar */
    e->out_gain = 1.0f / (1.0f + a / (1.0f - fb));

    for (uint32_t i = 0u; i < ECHO_MAX_DELAY; i++)
    {
        e->buf[i] = 0.0f;
    }
}

float echo_process(echo_t *e, float x)
{
    float d = e->buf[e->idx];            /* w[n-D] */
    float y = x + e->a * d;

    e->buf[e->idx] = x + e->fb * d;      /* w[n] */
    e->idx++;
    if (e->idx >= e->delay)
    {
        e->idx = 0u;
    }
    return y * e->out_gain;
}

uint16_t echo_process_adc12(echo_t *e, uint16_t adc12)
{
    float x = ((float)adc12 - (float)ECHO_ADC_MID) * (1.0f / 2048.0f);
    float y = echo_process(e, x) * 2048.0f + (float)ECHO_ADC_MID;

    if (y < 0.0f)     { y = 0.0f; }
    if (y > 4095.0f)  { y = 4095.0f; }
    return (uint16_t)y;
}