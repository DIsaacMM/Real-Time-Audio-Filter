/**
 * @file audio_app.h
 * @brief Interfaz de integración entre captura ADC+DMA, cadena DSP y salida I2S3+DMA (códec CS43L22).
 * @details Toda la temporización deriva del oscilador interno HSI de 16 MHz, manteniendo
 *          sincronizadas las frecuencias de muestreo de entrada y salida sin deriva de reloj:
 *          - **Entrada:** `TIM2 (TRGO) -> ADC1 CH1 (PA1)` a `100,000 Hz`.
 *          - **Diezmado FIR:** `100,000 Hz -> 25,000 Hz (M=4) -> 8,333.33 Hz (M=3)` (factor total 12).
 *          - **Salida I2S3:** `32 MHz / (256 * 15) = 8,333.33 Hz` (`I2SDIV = 7`, `ODD = 1`).
 */

#ifndef AUDIO_APP_H
#define AUDIO_APP_H

#include <stdint.h>
#include "audio_chain.h"

/** @name Parámetros de reloj, hardware y buffers DMA de audio
 *  @{
 */
#define AUDIO_ADC_FS_HZ      100000u    /**< Frecuencia de muestreo del ADC fijada por TIM2 (Hz) */
#define AUDIO_TIM2_CLK_HZ    16000000u  /**< Frecuencia de reloj de TIM2 (HSI sin PLL, APB1 sin divisor) */
#define AUDIO_MIC_CHANNEL    1u         /**< Canal analógico del micrófono (`ADC1_IN1` en pin `PA1`) */
#define AUDIO_ADC_BLOCK      240u       /**< Muestras por cada mitad del buffer ping-pong ADC (múltiplo de 12) */
#define AUDIO_I2S_FRAMES     64u        /**< Total de tramas estéreo en el buffer circular DMA de I2S */
/** @} */

/**
 * @brief Inicializa y pone en marcha los periféricos de entrada/salida y la cadena DSP.
 * @pre Debe invocarse **después** de inicializar el códec de audio mediante `jack_init()`.
 */
void audio_app_init(void);

/**
 * @brief Sondea (polling) y procesa los bloques del ADC disponibles en el buffer ping-pong.
 * @details Debe llamarse periódicamente desde el bucle principal (`main`).
 * @return Número de bloques del ADC procesados durante la llamada (`0`, `1` o `2`).
 */
uint32_t audio_app_poll(void);

#endif /* AUDIO_APP_H */