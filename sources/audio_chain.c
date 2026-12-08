/**
 * @file audio_chain.c
 * @brief Cadena DSP: ADC -> FIR (2 etapas) -> bloqueo DC -> eco -> reverb -> FIFO.
 * @details Implementa el procesamiento de muestras en tiempo real, incluyendo filtrado
 *          antisolapamiento y diezmado por 12, eliminación de componente continua (DC),
 *          efectos en serie (eco y reverberación), compensación de ganancia por modo,
 *          limitación suave y almacenamiento en un buffer circular FIFO libre de bloqueos
 *          para un único productor y un único consumidor (SPSC).
 *
 * @note Las funciones se compilan con `-O2` aunque el Makefile global utilice `-O0`,
 *       ya que a 16 MHz el lazo de convolución del FIR requiere optimización para cumplir
 *       con la restricción de tiempo real.
 */
#pragma GCC optimize ("O2")

#include "audio_chain.h"
#include "fir.h"
#include "fir_coefs.h"
#include "echo.h"
#include "reverb.h"

/** @def FIFO_SIZE
 *  @brief Capacidad del buffer FIFO de salida en muestras (debe ser potencia de 2). */
#define FIFO_SIZE   256u

/** @def FIFO_MASK
 *  @brief Máscara de bits para envolver índices circularmente en el FIFO. */
#define FIFO_MASK   (FIFO_SIZE - 1u)

/**
 * @struct fifo_t
 * @brief Buffer circular SPSC (Single-Producer Single-Consumer) para muestras de audio PCM de 16 bits.
 */
typedef struct
{
    volatile uint16_t head;              /**< Índice de escritura (modificado solo por el productor) */
    volatile uint16_t tail;              /**< Índice de lectura (modificado solo por el consumidor) */
    volatile int16_t  buf[FIFO_SIZE];    /**< Almacenamiento circular de muestras PCM */
} fifo_t;

static echo_t        s_echo;             /**< Instancia del procesador de eco */
static reverb_t      s_reverb;           /**< Instancia del procesador de reverberación */
static fifo_t        s_fifo_i2s;         /**< Cola FIFO entre la cadena DSP y la salida I2S */

static volatile audio_mode_t s_mode   = AUDIO_MODE_ECHO_REVERB; /**< Modo de efecto activo */
static volatile float        s_gain   = AUDIO_DEFAULT_GAIN;     /**< Ganancia maestra de salida */
static volatile uint8_t      s_primed = 0u;                     /**< Bandera de prellenado completado */

static float s_dc_x1 = 0.0f;             /**< Muestra de entrada anterior x[n-1] del filtro bloqueador de DC */
static float s_dc_y1 = 0.0f;             /**< Muestra de salida anterior y[n-1] del filtro bloqueador de DC */

static volatile uint32_t s_overruns  = 0u; /**< Contador de desbordamientos del FIFO (muestras descartadas) */
static volatile uint32_t s_underruns = 0u; /**< Contador de vaciados del FIFO (silencio insertado) */

/**
 * @brief Inserta una muestra en el buffer circular FIFO.
 * @param[in,out] f Puntero a la estructura FIFO.
 * @param[in]     v Muestra PCM de 16 bits con signo a insertar.
 * @return `1u` si la inserción tuvo éxito; `0u` si el FIFO estaba lleno.
 */
static uint8_t fifo_push(fifo_t *f, int16_t v)
{
    uint16_t next = (uint16_t)((f->head + 1u) & FIFO_MASK);

    if (next == f->tail)
    {
        return 0u;                       /* llena */
    }
    f->buf[f->head] = v;
    __asm volatile ("" ::: "memory");    /* Barrera de memoria: asegura escritura antes de actualizar head */
    f->head = next;
    return 1u;
}

/**
 * @brief Extrae una muestra del buffer circular FIFO.
 * @param[in,out] f Puntero a la estructura FIFO.
 * @param[out]    v Puntero donde se almacenará la muestra extraída.
 * @return `1u` si se extrajo una muestra válida; `0u` si el FIFO estaba vacío.
 */
static uint8_t fifo_pop(fifo_t *f, int16_t *v)
{
    if (f->tail == f->head)
    {
        return 0u;                       /* vacía */
    }
    *v = f->buf[f->tail];
    __asm volatile ("" ::: "memory");    /* Barrera de memoria: asegura lectura antes de liberar la ranura */
    f->tail = (uint16_t)((f->tail + 1u) & FIFO_MASK);
    return 1u;
}

/**
 * @brief Calcula la cantidad de muestras actualmente almacenadas en el FIFO.
 * @param[in] f Puntero constante a la estructura FIFO.
 * @return Número de muestras disponibles para lectura.
 */
static uint32_t fifo_level(const fifo_t *f)
{
    return (uint32_t)((f->head - f->tail) & FIFO_MASK);
}

/**
 * @brief Inicializa todos los bloques de la cadena DSP, efectos y contadores de diagnóstico.
 */
void audio_chain_init(void)
{
    firf_init();
    echo_init(&s_echo, FIR_FS_OUT_HZ, AUDIO_ECHO_DELAY_MS, AUDIO_ECHO_LEVEL, AUDIO_ECHO_FEEDBACK);
    reverb_init(&s_reverb, FIR_FS_OUT_HZ, AUDIO_REVERB_DELAY_MS, AUDIO_REVERB_G);

    s_fifo_i2s.head = s_fifo_i2s.tail = 0u;
    s_primed = 0u;
    s_dc_x1 = s_dc_y1 = 0.0f;
    s_overruns = s_underruns = 0u;
}

/**
 * @brief Establece el modo de efectos de audio activo.
 * @param[in] m Nuevo modo de operación (@ref audio_mode_t).
 */
void audio_chain_set_mode(audio_mode_t m)   { s_mode = m; }

/**
 * @brief Obtiene el modo de efectos de audio actualmente seleccionado.
 * @return Modo de operación activo (@ref audio_mode_t).
 */
audio_mode_t audio_chain_get_mode(void)     { return s_mode; }

/**
 * @brief Establece la ganancia lineal de salida de la cadena de audio.
 * @param[in] gain Factor de ganancia lineal.
 */
void audio_chain_set_gain(float gain)       { s_gain = gain; }

/**
 * @brief Obtiene la ganancia lineal de salida actual.
 * @return Factor de ganancia configurado.
 */
float audio_chain_get_gain(void)            { return s_gain; }

/** @name Factores de compensación de ganancia por modo
 *  @brief Compensan la atenuación inherente (`out_gain`) de los algoritmos de eco y reverb
 *         para mantener un volumen percibido uniforme al conmutar modos.
 *  @{
 */
#define MAKEUP_BYPASS       1.0f /**< Ganancia en modo directo (sin efectos) */
#define MAKEUP_ECHO         1.8f /**< Compensación para modo eco */
#define MAKEUP_REVERB       2.0f /**< Compensación para modo reverberación */
#define MAKEUP_ECHO_REVERB  3.0f /**< Compensación para eco + reverberación en serie */
/** @} */

/** @def LIM_KNEE
 *  @brief Umbral (rodilla) a partir del cual actúa la compresión suave del limitador. */
#define LIM_KNEE            0.6f

/**
 * @brief Limitador suave (soft-clipper) sin dependencia de `libm`.
 * @details Mantiene respuesta lineal hasta @ref LIM_KNEE y comprime asintóticamente
 *          hacia `±1.0` mediante la curva racional \f$ \frac{t}{1 + t} \f$, garantizando
 *          continuidad en la primera derivada (pendiente) en el punto de transición.
 *
 * @param[in] x Muestra de entrada normalizada.
 * @return Muestra limitada dentro del rango `(-1.0, 1.0)`.
 */
static float soft_limit(float x)
{
    float a = (x < 0.0f) ? -x : x;

    if (a <= LIM_KNEE)
    {
        return x;
    }

    float t = (a - LIM_KNEE) * (1.0f / (1.0f - LIM_KNEE));
    float y = LIM_KNEE + (1.0f - LIM_KNEE) * (t / (1.0f + t));

    return (x < 0.0f) ? -y : y;
}

/**
 * @brief Procesa una muestra ya diezmada a `FIR_FS_OUT_HZ` y la deposita en el FIFO de salida.
 * @details Ejecuta en orden:
 *          1. Filtro IIR pasa-altas de bloqueo de DC: \f$ y[n] = x[n] - x[n-1] + 0.995\,y[n-1] \f$
 *             (\f$ f_c \approx 6.6\text{ Hz} \f$ a 8.33 kHz).
 *          2. Actualización continua de las líneas de retardo de eco y reverb (evita clics al cambiar de modo).
 *          3. Selección de enrutamiento y ganancia de compensación según `s_mode`.
 *          4. Limitación suave, escalado a entero PCM de 16 bits con signo y envío al FIFO.
 *
 * @param[in] x Muestra filtrada en punto flotante normalizada.
 */
static void process_output_sample(float x)
{
    /* Bloqueo de DC: y[n] = x[n] - x[n-1] + 0.995*y[n-1]  (fc ~ 6.6 Hz a 8.3 kHz) */
    float y = x - s_dc_x1 + 0.995f * s_dc_y1;
    s_dc_x1 = x;
    s_dc_y1 = y;

    /* Los dos efectos corren siempre para que sus líneas de retardo estén al día
     * al cambiar de modo; el modo solo elige qué salida se usa. */
    audio_mode_t mode = s_mode;
    float e   = echo_process(&s_echo, y);
    float rin = ((unsigned)mode & 1u) ? e : y;
    float r   = reverb_process(&s_reverb, rin);

    float out = ((unsigned)mode & 2u) ? r : (((unsigned)mode & 1u) ? e : y);

    float makeup;
    switch (mode)
    {
        case AUDIO_MODE_ECHO:        makeup = MAKEUP_ECHO;        break;
        case AUDIO_MODE_REVERB:      makeup = MAKEUP_REVERB;      break;
        case AUDIO_MODE_ECHO_REVERB: makeup = MAKEUP_ECHO_REVERB; break;
        default:                     makeup = MAKEUP_BYPASS;      break;
    }

    out = soft_limit(out * s_gain * makeup) * 32767.0f;
    if (out > 32767.0f)  { out = 32767.0f; }
    if (out < -32767.0f) { out = -32767.0f; }

    int16_t s = (int16_t)out;
    if (fifo_push(&s_fifo_i2s, s) == 0u)  { s_overruns++; }
}

/**
 * @brief Alimenta un bloque de muestras crudas del ADC hacia la cadena DSP.
 * @details Divide la entrada en sub-bloques de tamaño máximo @ref FIRF_BLOCK_MAX, aplica el filtro
 *          FIR de dos etapas con factor de diezmado 12 y envía cada muestra resultante a
 *          `process_output_sample()`.
 *
 * @param[in] samples Puntero al arreglo de muestras de 12 bits sin signo del ADC.
 * @param[in] n       Número de muestras en el bloque (debe ser múltiplo de 12; el residuo se descarta).
 */
void audio_chain_push_adc(const uint16_t *samples, uint32_t n)
{
    float out[FIRF_BLOCK_MAX / 12u];

    while (n >= 12u)
    {
        uint32_t chunk = (n > FIRF_BLOCK_MAX) ? FIRF_BLOCK_MAX : (n - (n % 12u));
        uint32_t cnt   = firf_process_block(samples, chunk, out, 0);

        for (uint32_t j = 0u; j < cnt; j++)
        {
            process_output_sample(out[j]);
        }
        samples += chunk;
        n       -= chunk;
    }
}

/**
 * @brief Extrae tramas estéreo del FIFO para llenar el buffer DMA de I2S.
 * @details Espera hasta que el FIFO alcance el umbral @ref AUDIO_PREFILL_FRAMES antes de
 *          iniciar la reproducción. Duplica cada muestra mono en los canales izquierdo y derecho.
 *          Si el FIFO se vacía durante la reproducción, inserta silencio (`0`), incrementa
 *          `s_underruns` y reinicia el estado de prellenado.
 *
 * @param[out] dst    Puntero al buffer destino intercalado estéreo (`L, R, L, R...`).
 * @param[in]  frames Número de tramas estéreo a extraer.
 */
void audio_chain_pull_frames(int16_t *dst, uint32_t frames)
{
    if ((s_primed == 0u) && (fifo_level(&s_fifo_i2s) >= AUDIO_PREFILL_FRAMES))
    {
        s_primed = 1u;
    }

    for (uint32_t f = 0u; f < frames; f++)
    {
        int16_t s = 0;

        if (s_primed != 0u)
        {
            if (fifo_pop(&s_fifo_i2s, &s) == 0u)
            {
                s = 0;
                s_underruns++;
                s_primed = 0u;           /* vuelve a juntar el prefill */
            }
        }
        dst[2u * f]      = s;
        dst[2u * f + 1u] = s;
    }
}

/**
 * @brief Devuelve el número acumulado de desbordamientos (overruns) del FIFO.
 * @return Total de muestras descartadas por buffer lleno.
 */
uint32_t audio_chain_overruns(void)   { return s_overruns; }

/**
 * @brief Devuelve el número acumulado de subdesbordamientos (underruns) del FIFO.
 * @return Total de muestras en las que el FIFO estuvo vacío al solicitar audio.
 */
uint32_t audio_chain_underruns(void)  { return s_underruns; }

/**
 * @brief Devuelve la ocupación actual del FIFO en muestras.
 * @return Cantidad de muestras pendientes de reproducción.
 */
uint32_t audio_chain_fifo_level(void) { return fifo_level(&s_fifo_i2s); }