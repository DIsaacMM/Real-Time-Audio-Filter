/**
 * @file audio_chain.h
 * @brief Cadena DSP (`FIR -> Bloqueo DC -> Eco -> Reverb -> FIFO`) independiente del hardware.
 * @details Diseñada sin dependencias de CMSIS ni registros de periféricos, lo que permite
 *          compilarla y validarla directamente en PC mediante pruebas unitarias.
 *          - **Entrada:** Bloques de muestras crudas del ADC (`0..4095`) a `FIR_FS_IN_HZ`.
 *          - **Salida:** Tramas PCM estéreo de 16 bits con signo (`L, R` duplicados) a `FIR_FS_OUT_HZ`
 *            extraídas desde un FIFO circular SPSC por la ISR o polling del DMA de I2S3.
 */

#ifndef AUDIO_CHAIN_H
#define AUDIO_CHAIN_H

#include <stdint.h>

/**
 * @enum audio_mode_t
 * @brief Modos de enrutamiento de efectos disponibles en la cadena de audio.
 */
typedef enum
{
    AUDIO_MODE_BYPASS      = 0,   /**< Señal filtrada por FIR y bloqueo DC sin efectos */
    AUDIO_MODE_ECHO        = 1,   /**< Filtrado FIR + bloqueo DC + eco */
    AUDIO_MODE_REVERB      = 2,   /**< Filtrado FIR + bloqueo DC + reverberación */
    AUDIO_MODE_ECHO_REVERB = 3    /**< Filtrado FIR + bloqueo DC + eco y reverberación en serie */
} audio_mode_t;

/** @name Parámetros por defecto de efectos y ganancia de preamplificación
 *  @brief Configurados para la frecuencia de salida diezmada (`FIR_FS_OUT_HZ`).
 *  @{
 */
#define AUDIO_ECHO_DELAY_MS    300u   /**< Tiempo de retardo del eco en milisegundos */
#define AUDIO_ECHO_LEVEL       0.5f   /**< Nivel de mezcla de las repeticiones del eco */
#define AUDIO_ECHO_FEEDBACK    0.4f   /**< Coeficiente de realimentación del eco */
#define AUDIO_REVERB_DELAY_MS  35u    /**< Tiempo de retardo del filtro peine de reverberación (ms) */
#define AUDIO_REVERB_G         0.65f  /**< Ganancia de realimentación de la reverberación */
#define AUDIO_DEFAULT_GAIN     4.0f   /**< Ganancia lineal por defecto (compensa baja amplitud del MAX4466) */
/** @} */

/** @def AUDIO_PREFILL_FRAMES
 *  @brief Cantidad mínima de muestras acumuladas en el FIFO antes de iniciar la reproducción I2S
 *         para absorber fluctuaciones (jitter) entre productor y consumidor. */
#define AUDIO_PREFILL_FRAMES   96u

/**
 * @brief Inicializa los filtros, efectos, variables de estado y contadores del FIFO.
 */
void audio_chain_init(void);

/**
 * @brief Selecciona el modo de operación de efectos de la cadena DSP.
 * @param[in] m Nuevo modo de audio (@ref audio_mode_t).
 */
void audio_chain_set_mode(audio_mode_t m);

/**
 * @brief Consulta el modo de operación de efectos actualmente activo.
 * @return Modo de audio configurado (@ref audio_mode_t).
 */
audio_mode_t audio_chain_get_mode(void);

/**
 * @brief Ajusta la ganancia lineal maestra aplicada antes del limitador suave.
 * @param[in] gain Factor de ganancia lineal.
 */
void audio_chain_set_gain(float gain);

/**
 * @brief Obtiene la ganancia lineal maestra actualmente configurada.
 * @return Factor de ganancia actual.
 */
float audio_chain_get_gain(void);

/**
 * @brief Introduce un bloque de muestras crudas del ADC en la cadena DSP.
 * @details Ejecuta el filtrado FIR con diezmado por 12, bloqueo de DC, efectos y deposita
 *          las muestras resultantes en el FIFO de salida.
 * @param[in] samples Puntero al arreglo de muestras ADC de 12 bits (`0..4095`).
 * @param[in] n       Cantidad de muestras en `samples` (debe ser múltiplo de 12).
 */
void audio_chain_push_adc(const uint16_t *samples, uint32_t n);

/**
 * @brief Extrae tramas estéreo del FIFO para abastecer el buffer DMA de transmisión I2S3.
 * @param[out] dst    Buffer destino intercalado (`L, R, L, R...`).
 * @param[in]  frames Número de tramas estéreo a escribir en `dst`.
 */
void audio_chain_pull_frames(int16_t *dst, uint32_t frames);

/** @name Contadores de diagnóstico del buffer circular FIFO
 *  @{
 */

/**
 * @brief Obtiene el total de muestras descartadas por desbordamiento (FIFO lleno).
 * @return Número acumulado de overruns.
 */
uint32_t audio_chain_overruns(void);

/**
 * @brief Obtiene el total de muestras rellenadas con silencio por vaciado (FIFO vacío).
 * @return Número acumulado de underruns.
 */
uint32_t audio_chain_underruns(void);

/**
 * @brief Consulta el número de muestras actualmente almacenadas en el FIFO.
 * @return Nivel de ocupación actual en muestras.
 */
uint32_t audio_chain_fifo_level(void);

/** @} */

#endif /* AUDIO_CHAIN_H */