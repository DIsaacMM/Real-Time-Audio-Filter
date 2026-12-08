/**
 * @file reverb.h
 * @brief Reverb tipo peine (comb) en tiempo real, C99, sin librerias externas.
 *
 * Equivalente a generar_ir_reverb() + aplicar_reverb()
 *   h(n) = delta(n) + g*delta(n-D) + g^2*delta(n-2D) + ...
 * Forma recursiva:  y[n] = x[n] + g * y[n-D]
 * Solo guarda D muestras en lugar de n_ecos*D.
 *
 */

#ifndef REVERB_H
#define REVERB_H

#include <stdint.h>

/** Retardo maximo en muestras. 2048 floats = 8 KB de RAM por instancia. */
#define REVERB_MAX_DELAY 2048u

/** Maximo valor de g permitido (g >= 1 haria el filtro inestable). */
#define REVERB_MAX_G 0.95f

/** Punto medio del ADC de 12 bits (senal centrada en 1.65 V). */
#define REVERB_ADC_MID 2048

typedef struct
{
    float    buf[REVERB_MAX_DELAY];  /**< Linea de retardo y[n-D]           */
    uint32_t delay;                  /**< D en muestras                     */
    uint32_t idx;                    /**< Indice circular                   */
    float    g;                      /**< Ganancia de realimentacion        */
    float    out_gain;               /**< Ganancia de salida (default 1-g)  */
} reverb_t;

/**
 * @brief Inicializa el reverb y limpia la linea de retardo.
 * @param r        Instancia
 * @param fs_hz    Frecuencia de muestreo real del sistema (Hz)
 * @param delay_ms Retardo D en milisegundos (ej. 35)
 * @param g        Ganancia de eco, 0 <= g <= REVERB_MAX_G (ej. 0.65)
 * @note  D se recorta a REVERB_MAX_DELAY; si D*fs lo excede, el eco sale mas corto.
 */
void reverb_init(reverb_t *r, uint32_t fs_hz, uint32_t delay_ms, float g);

/** @brief Cambia la ganancia de salida (default es 1-g). */
void reverb_set_output_gain(reverb_t *r, float gain);

/** @brief Procesa una muestra float (rango nominal -1.0 a 1.0). */
float reverb_process(reverb_t *r, float x);

/**
 * @brief Procesa una muestra del ADC (0..4095, centrada en 2048) y devuelve
 *        una muestra 0..4095 centrada en 2048, lista para DAC/PWM/UART.
 */
uint16_t reverb_process_adc12(reverb_t *r, uint16_t adc12);

#endif /* REVERB_H */