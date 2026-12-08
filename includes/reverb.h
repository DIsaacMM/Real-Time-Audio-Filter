/**
 * @file reverb.h
 * @brief Efecto de reverberación tipo filtro peine (comb filter) en tiempo real (C99, sin dependencias).
 * @details Implementa de forma recursiva la respuesta al impulso infinita:
 *          \f[
 *          h[n] = \delta[n] + g\,\delta[n-D] + g^2\,\delta[n-2D] + \dots
 *          \f]
 *          mediante la ecuación en diferencias:
 *          \f[
 *          y[n] = x[n] + g \cdot y[n - D]
 *          \f]
 *          requiriendo almacenar únicamente \f$ D \f$ muestras en RAM en lugar de toda la cola de ecos.
 */

#ifndef REVERB_H
#define REVERB_H

#include <stdint.h>

/** @def REVERB_MAX_DELAY
 *  @brief Retardo máximo permitido en muestras (`2048 floats = 8 KB` de RAM por instancia). */
#define REVERB_MAX_DELAY 2048u

/** @def REVERB_MAX_G
 *  @brief Coeficiente máximo de realimentación permitido (\f$ g \ge 1 \f$ volvería inestable el filtro IIR). */
#define REVERB_MAX_G 0.95f

/** @def REVERB_ADC_MID
 *  @brief Punto medio (nivel cero de CA) para muestras de ADC de 12 bits (señal centrada en `1.65 V`). */
#define REVERB_ADC_MID 2048

/**
 * @struct reverb_t
 * @brief Estructura de contexto y estado interno de una instancia de filtro peine de reverberación.
 */
typedef struct
{
    float    buf[REVERB_MAX_DELAY];  /**< Línea de retardo circular \f$ y[n-D] \f$ */
    uint32_t delay;                  /**< Longitud del retardo \f$ D \f$ en muestras */
    uint32_t idx;                    /**< Índice circular actual de acceso al buffer */
    float    g;                      /**< Factor de ganancia de realimentación */
    float    out_gain;               /**< Ganancia de atenuación de salida (por defecto `1.0f - g`) */
} reverb_t;

/**
 * @brief Inicializa una instancia de reverberación y pone en cero su línea de retardo.
 * @param[out] r        Puntero a la estructura @ref reverb_t a inicializar.
 * @param[in]  fs_hz    Frecuencia de muestreo real del sistema en Hz.
 * @param[in]  delay_ms Tiempo de retardo \f$ D \f$ en milisegundos (p. ej., `35`).
 * @param[in]  g        Ganancia de realimentación en el rango `[0.0, REVERB_MAX_G]` (p. ej., `0.65`).
 * @note El retardo en muestras se recorta a @ref REVERB_MAX_DELAY; si `delay_ms * fs_hz / 1000`
 *       supera este límite, la cola de reverberación tendrá un retardo base menor al solicitado.
 */
void reverb_init(reverb_t *r, uint32_t fs_hz, uint32_t delay_ms, float g);

/**
 * @brief Sobrescribe la ganancia lineal de salida de la instancia de reverberación.
 * @param[in,out] r    Puntero a la instancia @ref reverb_t.
 * @param[in]     gain Nuevo factor de ganancia de salida (por defecto `1.0f - g`).
 */
void reverb_set_output_gain(reverb_t *r, float gain);

/**
 * @brief Procesa una muestra normalizada en punto flotante a través del filtro peine.
 * @param[in,out] r Puntero a la instancia @ref reverb_t.
 * @param[in]     x Muestra de entrada en el rango nominal `[-1.0, 1.0]`.
 * @return Muestra reverberada escalada por `r->out_gain`.
 */
float reverb_process(reverb_t *r, float x);

/**
 * @brief Procesa una muestra cruda de ADC de 12 bits sin signo y devuelve el resultado en el mismo formato.
 * @details Centra la entrada alrededor de @ref REVERB_ADC_MID, aplica el procesamiento en punto
 *          flotante y reescala con saturación al rango `0..4095` listo para DAC, PWM o UART.
 * @param[in,out] r     Puntero a la instancia @ref reverb_t.
 * @param[in]     adc12 Muestra de entrada de 12 bits (`0..4095`, centrada en `2048`).
 * @return Muestra procesada saturada al rango `0..4095`.
 */
uint16_t reverb_process_adc12(reverb_t *r, uint16_t adc12);

#endif /* REVERB_H */