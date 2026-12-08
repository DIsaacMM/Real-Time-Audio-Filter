/**
 * @file audio_app.h
 * @brief Une el microfono (ADC+DMA), la cadena DSP y la salida I2S3+DMA (jack CS43L22).
 *
 * Reloj de muestreo (todo sale del HSI de 16 MHz, asi que las tasas quedan casadas):
 *   TIM2 (TRGO) -> ADC1 canal 1 (PA1) a 100,000 Hz
 *   FIR: 100,000 -> 25,000 -> 8,333.33 Hz  (diezmado 4 y 3)
 *   I2S3: 32 MHz / (256 * 15) = 8,333.33 Hz  (I2SDIV = 7, ODD = 1)
 */
#ifndef AUDIO_APP_H
#define AUDIO_APP_H

#include <stdint.h>
#include "audio_chain.h"

#define AUDIO_ADC_FS_HZ      100000u    /* tasa del ADC (la fija TIM2)                */
#define AUDIO_TIM2_CLK_HZ    16000000u  /* reloj de TIM2: HSI sin PLL, APB1 sin divisor */
#define AUDIO_MIC_CHANNEL    1u         /* ADC1_IN1 = PA1                              */
#define AUDIO_ADC_BLOCK      240u       /* muestras por mitad del buffer (multiplo de 12) */
#define AUDIO_I2S_FRAMES     64u        /* tramas estereo en el buffer del DMA de I2S  */

/** Pone todo en marcha (llamar DESPUES de jack_init()). */
void audio_app_init(void);

/** Llamar en el lazo principal: procesa los bloques del ADC que ya llegaron.
 *  Devuelve cuantos bloques proceso (0, 1 o 2). */
uint32_t audio_app_poll(void);

#endif
