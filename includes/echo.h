/**
 * @file echo.h
 * @brief Efecto de eco digital en tiempo real (C99) con repetición única o múltiple decaimiento.
 * @details Implementa la línea de retardo con realimentación descrita por:
 *          \f[
 *          w[n] = x[n] + f_b \cdot w[n - D]
 *          \f]
 *          \f[
 *          y[n] = g_{\text{out}} \cdot \left(x[n] + a \cdot w[n - D]\right)
 *          \f]
 *          - Si \f$ f_b = 0 \f$: produce un único eco (\f$ y[n] \propto x[n] + a\,x[n-D] \f$).
 *          - Si \f$ 0 < f_b < 1 \f$: produce múltiples repeticiones con amplitudes decrecientes
 *            \f$ a,\; a\cdot f_b,\; a\cdot f_b^2,\; \dots \f$
 */

#ifndef ECHO_H
#define ECHO_H

#include <stdint.h>

/** @def ECHO_MAX_DELAY
 *  @brief Capacidad máxima de la línea de retardo en muestras (4096 floats = 16 KB RAM; ~512 ms a 8 kHz). */
#define ECHO_MAX_DELAY 4096u

/** @def ECHO_MAX_FB
 *  @brief Límite superior permitido para el coeficiente de realimentación para garantizar estabilidad. */
#define ECHO_MAX_FB    0.95f

/** @def ECHO_ADC_MID
 *  @brief Punto medio (nivel cero de CA) para muestras de ADC de 12 bits sin signo. */
#define ECHO_ADC_MID   2048

/**
 * @struct echo_t
 * @brief Estructura de contexto y estado interno de una instancia de eco digital.
 */
typedef struct
{
    float    buf[ECHO_MAX_DELAY]; /**< Buffer circular de la línea de retardo \f$ w[n-D] \f$ */
    uint32_t delay;               /**< Longitud efectiva del retardo \f$ D \f$ en muestras */
    uint32_t idx;                 /**< Índice circular actual de lectura/escritura */
    float    a;                   /**< Nivel relativo (ganancia directa) de las repeticiones */
    float    fb;                  /**< Coeficiente de realimentación de la línea de retardo */
    float    out_gain;            /**< Factor de normalización de salida para evitar saturación */
} echo_t;

/**
 * @brief Inicializa una instancia de eco, acota sus parámetros y limpia su buffer.
 * @param[out] e        Puntero a la estructura @ref echo_t a inicializar.
 * @param[in]  fs_hz    Frecuencia de muestreo real del sistema en Hz.
 * @param[in]  delay_ms Tiempo de retardo deseado en milisegundos.
 * @param[in]  a        Nivel de amplitud del eco (`0.0f` a `1.0f`).
 * @param[in]  fb       Coeficiente de realimentación (`0.0f` = eco único; máximo @ref ECHO_MAX_FB).
 */
void echo_init(echo_t *e, uint32_t fs_hz, uint32_t delay_ms, float a, float fb);

/**
 * @brief Procesa una muestra normalizada en punto flotante a través del efecto de eco.
 * @param[in,out] e Puntero a la instancia @ref echo_t.
 * @param[in]     x Muestra de entrada en el rango nominal `[-1.0, 1.0]`.
 * @return Muestra procesada normalizada.
 */
float echo_process(echo_t *e, float x);

/**
 * @brief Procesa una muestra cruda de ADC de 12 bits sin signo y devuelve el resultado en el mismo formato.
 * @param[in,out] e     Puntero a la instancia @ref echo_t.
 * @param[in]     adc12 Muestra de entrada de 12 bits (`0..4095`, centrada en @ref ECHO_ADC_MID).
 * @return Muestra resultante saturada al rango `0..4095`.
 */
uint16_t echo_process_adc12(echo_t *e, uint16_t adc12);

#endif /* ECHO_H */