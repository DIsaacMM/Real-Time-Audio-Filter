/**
 * @file audio_app.c
 * @brief Aplicación de procesamiento de audio en tiempo real (Micrófono -> FIR -> Eco/Reverb -> Jack).
 * @details Coordina los periféricos GPIO, TIM2, ADC1, DMA2, I2S3 y DMA1 en una arquitectura
 *          de doble buffer (ping-pong) para adquirir muestras del micrófono, procesarlas
 *          en la cadena DSP (`audio_chain`) y enviarlas al códec de audio por I2S.
 */

#include "audio_app.h"
#include "stm32f4xx.h"
#include "GPIO.h"
#include "ADC.h"
#include "DMA.h"
#include "I2S.h"
#include "Mic.h"

/** @brief Buffer circular ping-pong de doble bloque para las muestras crudas del ADC. */
static uint16_t s_adc_buf[2u * AUDIO_ADC_BLOCK];

/** @brief Buffer circular estéreo intercalado (L, R, L, R...) para transmisión por I2S. */
static int16_t  s_i2s_buf[2u * AUDIO_I2S_FRAMES];

/**
 * @brief Configura el temporizador TIM2 como fuente de disparo (TRGO) para el ADC.
 * @details Establece el periodo de muestreo a @ref AUDIO_ADC_FS_HZ (100 kHz con reloj de 16 MHz)
 *          generando un pulso TRGO en cada evento de actualización (`MMS = 010`).
 *          El contador permanece detenido hasta que `mic_startDMA()` habilita el bit `CEN`.
 */
static void tim2_adc_trigger_init(void)
{
    TIM2->CR1  = 0u;                                          /**< Detenido, modo ascendente continuo */
    TIM2->DIER = 0u;                                          /**< Sin interrupciones habilitadas */
    TIM2->PSC  = 0u;                                          /**< Prescaler 1:1 */
    TIM2->ARR  = (AUDIO_TIM2_CLK_HZ / AUDIO_ADC_FS_HZ) - 1u;  /**< 16 MHz / 160 = 100 kHz */
    TIM2->CR2  = (TIM2->CR2 & ~TIM_CR2_MMS) | TIM_CR2_MMS_1;  /**< MMS = 010: evento Update -> TRGO */
    TIM2->CNT  = 0u;                                          /**< Reinicia el contador */
    TIM2->EGR  = TIM_EGR_UG;                                  /**< Carga registros sombra */
    TIM2->SR   = 0u;                                          /**< Limpia banderas de estado */
}

/**
 * @brief Rutina de atención a interrupción (ISR) para DMA1 Stream 5 (transmisión I2S3).
 * @details Atiende los eventos de mitad de transferencia (`HTIF5`) y transferencia completa (`TCIF5`)
 *          solicitando nuevas tramas procesadas a `audio_chain_pull_frames()` para rellenar la
 *          mitad del buffer que acaba de ser enviada. También limpia banderas de error si ocurren.
 */
void DMA1_Stream5_IRQHandler(void)
{
    uint32_t isr = DMA1->HISR;

    if ((isr & DMA_HISR_HTIF5) != 0u)
    {
        DMA1->HIFCR = DMA_HIFCR_CHTIF5;
        audio_chain_pull_frames(&s_i2s_buf[0], AUDIO_I2S_FRAMES / 2u);
    }
    if ((isr & DMA_HISR_TCIF5) != 0u)
    {
        DMA1->HIFCR = DMA_HIFCR_CTCIF5;
        audio_chain_pull_frames(&s_i2s_buf[AUDIO_I2S_FRAMES], AUDIO_I2S_FRAMES / 2u);
    }
    if ((isr & (DMA_HISR_TEIF5 | DMA_HISR_DMEIF5 | DMA_HISR_FEIF5)) != 0u)
    {
        DMA1->HIFCR = DMA_HIFCR_CTEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
    }
}

/**
 * @brief Inicializa la cadena DSP y los periféricos de entrada/salida de audio.
 * @details Configura en secuencia:
 *          1. El estado interno de `audio_chain`.
 *          2. La salida I2S3 (~8,333.33 Hz) con DMA1 Stream 5 en modo circular e interrupciones,
 *             iniciando con el buffer en silencio hasta alcanzar el prellenado.
 *          3. La entrada analógica del micrófono en PA1 (ADC1) disparada por TIM2 y transferida
 *             por DMA2 Stream 0 en modo circular de doble bloque.
 */
void audio_app_init(void)
{
    audio_chain_init();

    /* 1. Salida: I2S3 a 8,333.33 Hz con DMA circular; empieza en silencio.
     *    (el buffer ya está en ceros: audio_chain_pull_frames da ceros hasta tener prefill) */
    for (uint32_t i = 0u; i < (2u * AUDIO_I2S_FRAMES); i++)
    {
        s_i2s_buf[i] = 0;
    }
    i2s_pll_init();
    i2s_init();
    i2s_configDMA((uint16_t *)(void *)s_i2s_buf, (uint16_t)(2u * AUDIO_I2S_FRAMES));
    dma_enableInterrupts(DMA_1, 5);
    i2s_startDMA();

    /* 2. Entrada: TIM2 -> ADC1 (PA1) -> DMA2 Stream 0, buffer circular de 2 bloques */
    gpio_initPort(A);
    tim2_adc_trigger_init();
    mic_initDMA(adc1, (uint8_t)AUDIO_MIC_CHANNEL, A, 1, s_adc_buf, (uint16_t)AUDIO_ADC_BLOCK);
    mic_startDMA(adc1);
}

/**
 * @brief Sondea (polling) la disponibilidad de nuevos bloques del ADC y los procesa.
 * @details Verifica si la primera mitad (`mic_isHalfReady()`) o la segunda mitad (`mic_isFullReady()`)
 *          del buffer ping-pong del ADC está lista y envía el bloque correspondiente a
 *          `audio_chain_push_adc()`. Debe llamarse periódicamente desde el bucle principal.
 *
 * @return Número de bloques del ADC procesados en esta llamada (0, 1 o 2).
 */
uint32_t audio_app_poll(void)
{
    uint32_t n = 0u;

    if (mic_isHalfReady())
    {
        audio_chain_push_adc(&s_adc_buf[0], AUDIO_ADC_BLOCK);
        n++;
    }
    if (mic_isFullReady())
    {
        audio_chain_push_adc(&s_adc_buf[AUDIO_ADC_BLOCK], AUDIO_ADC_BLOCK);
        n++;
    }
    return n;
}