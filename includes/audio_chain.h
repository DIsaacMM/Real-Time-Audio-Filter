/**
 * @file audio_chain.h
 * @brief Cadena DSP (FIR -> DC -> echo -> reverb) independiente del hardware.
 *
 * Entra: muestras del ADC (0..4095) a FIR_FS_IN_HZ, desde la ISR del DMA del ADC.
 * Sale:  muestras int16 a FIR_FS_OUT_HZ por un FIFO que consume la ISR del DMA de I2S3
 *        (estereo: la misma muestra en L y R).
 * No incluye CMSIS, asi que se puede probar en la PC.
 */

#ifndef AUDIO_CHAIN_H
#define AUDIO_CHAIN_H

#include <stdint.h>

typedef enum
{
    AUDIO_MODE_BYPASS      = 0,   /* solo FIR + bloqueo de DC */
    AUDIO_MODE_ECHO        = 1,
    AUDIO_MODE_REVERB      = 2,
    AUDIO_MODE_ECHO_REVERB = 3    /* en serie: eco y luego reverb */
} audio_mode_t;

/** Parametros de los efectos (a FIR_FS_OUT_HZ). */
#define AUDIO_ECHO_DELAY_MS    300u
#define AUDIO_ECHO_LEVEL       0.5f
#define AUDIO_ECHO_FEEDBACK    0.4f
#define AUDIO_REVERB_DELAY_MS  35u
#define AUDIO_REVERB_G         0.65f
#define AUDIO_DEFAULT_GAIN     4.0f   /* ganancia de salida (el MAX4466 entrega poca amplitud) */

/** Muestras que se juntan antes de empezar a entregar audio (absorbe jitter). */
#define AUDIO_PREFILL_FRAMES   96u

void         audio_chain_init(void);
void         audio_chain_set_mode(audio_mode_t m);
audio_mode_t audio_chain_get_mode(void);
void         audio_chain_set_gain(float gain);
float        audio_chain_get_gain(void);

/** Llamar desde main con cada bloque de muestras crudas del ADC (0..4095). */
void audio_chain_push_adc(const uint16_t *samples, uint32_t n);

/** Llamar desde la ISR de I2S: llena 'frames' tramas estereo (L,R intercaladas). */
void audio_chain_pull_frames(int16_t *dst, uint32_t frames);

/** Contadores de diagnostico. */
uint32_t audio_chain_overruns(void);    /* FIFO I2S llena: se descartaron muestras */
uint32_t audio_chain_underruns(void);   /* FIFO I2S vacia: se sacaron ceros        */
uint32_t audio_chain_fifo_level(void);  /* tramas en el FIFO I2S                   */

#endif /* AUDIO_CHAIN_H */
