/**
 * @file echo.c
 * @brief Implementación del efecto de eco digital mediante línea de retardo con realimentación.
 * @details Implementa la ecuación en diferencias con estado interno:
 *          \f$ w[n] = x[n] + f_b \cdot w[n - D] \f$
 *          \f$ y[n] = g_{\text{out}} \cdot (x[n] + a \cdot w[n - D]) \f$
 *
 * @note Compilado con `-O2` para asegurar ejecución en tiempo real a 16 MHz.
 */
#pragma GCC optimize ("O2")   /* a 16 MHz el efecto no debe compilarse en -O0 */

#include "echo.h"
#include <stdint.h>

/**
 * @brief Inicializa la estructura y línea de retardo del efecto de eco.
 * @details Calcula la longitud del retardo en muestras a partir de `fs_hz` y `delay_ms`,
 *          acota los parámetros dentro de los límites seguros definidos en `echo.h`,
 *          calcula la ganancia de salida para evitar saturación ante el peor caso de serie
 *          geométrica \f$ 1 + \frac{a}{1 - f_b} \f$ y limpia el buffer circular.
 *
 * @param[out] e        Puntero a la instancia @ref echo_t a inicializar.
 * @param[in]  fs_hz    Frecuencia de muestreo en Hz.
 * @param[in]  delay_ms Tiempo de retardo del eco en milisegundos.
 * @param[in]  a        Amplitud relativa (mezcla) de las repeticiones `[0.0, 1.0]`.
 * @param[in]  fb       Coeficiente de realimentación `[0.0, ECHO_MAX_FB]`.
 */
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
    /* Peor caso de amplitud: 1 + a/(1-fb); se divide para no saturar */
    e->out_gain = 1.0f / (1.0f + a / (1.0f - fb));

    for (uint32_t i = 0u; i < ECHO_MAX_DELAY; i++)
    {
        e->buf[i] = 0.0f;
    }
}

/**
 * @brief Procesa una muestra en punto flotante a través del efecto de eco.
 * @param[in,out] e Puntero a la instancia @ref echo_t.
 * @param[in]     x Muestra de entrada normalizada.
 * @return Muestra procesada escalada por `e->out_gain`.
 */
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

/**
 * @brief Procesa directamente una muestra cruda de ADC de 12 bits sin signo.
 * @details Centra la muestra alrededor de @ref ECHO_ADC_MID, normaliza a `[-1.0, 1.0]`,
 *          aplica `echo_process()` y reconvierte con saturación al rango `[0, 4095]`.
 *
 * @param[in,out] e     Puntero a la instancia @ref echo_t.
 * @param[in]     adc12 Muestra de entrada de 12 bits `[0..4095]`.
 * @return Muestra resultante en formato de 12 bits `[0..4095]`.
 */
uint16_t echo_process_adc12(echo_t *e, uint16_t adc12)
{
    float x = ((float)adc12 - (float)ECHO_ADC_MID) * (1.0f / 2048.0f);
    float y = echo_process(e, x) * 2048.0f + (float)ECHO_ADC_MID;

    if (y < 0.0f)     { y = 0.0f; }
    if (y > 4095.0f)  { y = 4095.0f; }
    return (uint16_t)y;
}