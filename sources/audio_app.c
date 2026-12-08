/**
 * @file audio_app.c
 * @brief Microfono -> FIR -> eco/reverb -> jack, sobre los drivers de GPIO/ADC/DMA/I2S/Mic.
 */
#include "audio_app.h"
#include "stm32f4xx.h"
#include "GPIO.h"
#include "ADC.h"
#include "DMA.h"
#include "I2S.h"
#include "Mic.h"

static uint16_t s_adc_buf[2u * AUDIO_ADC_BLOCK];       /* ping-pong del ADC */
static int16_t  s_i2s_buf[2u * AUDIO_I2S_FRAMES];      /* L,R,L,R,... para I2S */

/* TIM2: genera el disparo (TRGO) del ADC a AUDIO_ADC_FS_HZ. No lo arranca:
 * mic_startDMA() pone CEN cuando el DMA ya esta listo. */
static void tim2_adc_trigger_init(void)
{
    TIM2->CR1  = 0u;                                          /* parado, modo continuo */
    TIM2->DIER = 0u;                                          /* sin interrupciones   */
    TIM2->PSC  = 0u;
    TIM2->ARR  = (AUDIO_TIM2_CLK_HZ / AUDIO_ADC_FS_HZ) - 1u;  /* 16 MHz / 160 = 100 kHz */
    TIM2->CR2  = (TIM2->CR2 & ~TIM_CR2_MMS) | TIM_CR2_MMS_1; /* MMS = 010: update -> TRGO */
    TIM2->CNT  = 0u;
    TIM2->EGR  = TIM_EGR_UG;
    TIM2->SR   = 0u;
}

/* ISR del DMA de I2S3 (DMA1 Stream 5): rellena la mitad que ya se transmitio. */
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

void audio_app_init(void)
{
    audio_chain_init();

    /* 1. Salida: I2S3 a 8,333.33 Hz con DMA circular; empieza en silencio.
     *    (el buffer ya esta en ceros: audio_chain_pull_frames da ceros hasta tener prefill) */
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
