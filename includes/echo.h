/**
 * @file echo.h
 * @brief Eco en tiempo real (C99). Un eco o varios ecos decayendo.
 *
 *   w[n] = x[n] + fb * w[n-D]      (linea de retardo)
 *   y[n] = x[n] + a  * w[n-D]
 *
 * fb = 0      -> un solo eco:  y[n] = x[n] + a*x[n-D]
 * 0 < fb < 1  -> ecos repetidos con amplitudes a, a*fb, a*fb^2, ...
 */
#ifndef ECHO_H
#define ECHO_H

#include <stdint.h>

#define ECHO_MAX_DELAY 4096u      /* 16 KB de RAM. A 8 kHz = 512 ms maximo */
#define ECHO_MAX_FB    0.95f
#define ECHO_ADC_MID   2048

typedef struct
{
    float    buf[ECHO_MAX_DELAY];
    uint32_t delay;
    uint32_t idx;
    float    a;
    float    fb;
    float    out_gain;
} echo_t;

/** fs_hz: frecuencia de muestreo real, delay_ms: retardo, a: nivel del eco (0..1),
 *  fb: realimentacion (0 = un solo eco). */
void     echo_init(echo_t *e, uint32_t fs_hz, uint32_t delay_ms, float a, float fb);
float    echo_process(echo_t *e, float x);
/** Muestra del ADC 0..4095 (centrada en 2048) -> muestra 0..4095 */
uint16_t echo_process_adc12(echo_t *e, uint16_t adc12);

#endif