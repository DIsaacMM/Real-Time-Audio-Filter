/**
 * @file main.c
 * @brief Pipeline completo de audio en tiempo real con medición de carga de CPU y diagnóstico por LEDs.
 * @details Ejecuta la cadena `Micrófono (ADC1/DMA2) -> FIR 2 etapas -> Bloqueo DC -> Eco/Reverb -> I2S3/DMA1 -> Jack`
 *          operando íntegramente por sondeo (polling) de banderas DMA sin interrupciones.
 *
 *          **Modos de operación (Botón azul de usuario PA0):**
 *          - `0` (`MODE_NOFIR`): Diezmado crudo (`PICK`), sin filtro FIR ni efectos.
 *          - `1` (`MODE_BYPASS`): Filtro FIR de 21 + 61 taps, sin efectos.
 *          - `2` (`MODE_ECHO`): Filtro FIR + eco.
 *          - `3` (`MODE_REVERB`): Filtro FIR + reverberación.
 *          - `4` (`MODE_ECHO_REV`): Filtro FIR + eco + reverberación en serie.
 *
 *          **Indicadores LED (Puerto D):**
 *          - Verde (`PD12`): Audio en ejecución; parpadea tantas veces como el número de modo (1..4) cada ~1.2 s.
 *          - Naranja (`PD13`): Modo `0` (`SIN FIR`) activo o fase inicial de arranque.
 *          - Rojo (`PD14`): Sobrecarga de CPU (procesamiento de bloque excedió 2.4 ms / 38,400 ciclos).
 *          - Azul (`PD15`): Error de flujo (underrun/overrun en FIFO o falta de bloques del ADC).
 *
 * @note Compilado con `-O2` para cumplir con el presupuesto de tiempo real a 16 MHz.
 */

#pragma GCC optimize ("O2")      /* igual que audio_chain.c: a 16 MHz el FIR necesita -O2 */

#include <stdint.h>
#include "stm32f4xx.h"
#include "GPIO.h"
#include "I2C.h"
#include "CS43L22.h"
#include "I2S.h"
#include "DMA.h"
#include "Jack.h"
#include "Timer.h"
#include "ADC.h"
#include "Mic.h"
#include "fir.h"
#include "echo.h"
#include "reverb.h"
#include "audio_chain.h"   /* parámetros AUDIO_ECHO_* / AUDIO_REVERB_* */
#include "fir_coefs.h"     /* FIR_FS_OUT_HZ */
#include "audio_app.h"     /* solo para las macros AUDIO_ADC_* y AUDIO_I2S_FRAMES */

/** @def CPU_HZ
 *  @brief Frecuencia de reloj del núcleo Cortex-M4 en Hz (16 MHz HSI). */
#define CPU_HZ           16000000u

/** @def BLOCK_CYCLES
 *  @brief Presupuesto máximo de ciclos de reloj por bloque ADC (`160 * 240 = 38,400` ciclos = 2.4 ms). */
#define BLOCK_CYCLES     ((CPU_HZ / AUDIO_ADC_FS_HZ) * AUDIO_ADC_BLOCK)

/** @def OUT_GAIN
 *  @brief Ganancia maestra por defecto de salida. */
#define OUT_GAIN         AUDIO_DEFAULT_GAIN

/** @name Modos de procesamiento seleccionables con el botón de usuario
 *  @{
 */
#define MODE_NOFIR       0u /**< Diezmado directo sin filtrado FIR ni efectos */
#define MODE_BYPASS      1u /**< Filtrado FIR activo, sin efectos */
#define MODE_ECHO        2u /**< Filtrado FIR + eco */
#define MODE_REVERB      3u /**< Filtrado FIR + reverberación */
#define MODE_ECHO_REV    4u /**< Filtrado FIR + eco y reverberación en serie */
#define MODE_COUNT       5u /**< Cantidad total de modos en el ciclo */
/** @} */

/** @name Ganancias de compensación y umbral de limitación
 *  @{
 */
#define MAKEUP_BYPASS       1.0f /**< Compensación para modos sin efectos */
#define MAKEUP_ECHO         1.8f /**< Compensación para modo eco */
#define MAKEUP_REVERB       2.0f /**< Compensación para modo reverberación */
#define MAKEUP_ECHO_REVERB  3.0f /**< Compensación para modo eco + reverberación */
#define LIM_KNEE            0.6f /**< Umbral (rodilla) del limitador suave */
/** @} */

/** @name Parámetros de buffers FIFO e I2S
 *  @{
 */
#define FIFO_SIZE        256u                /**< Tamaño del buffer FIFO en muestras (potencia de 2) */
#define FIFO_MASK        (FIFO_SIZE - 1u)    /**< Máscara circular del FIFO */
#define PREFILL          96u                 /**< Nivel mínimo de prellenado antes de iniciar lectura I2S */
#define I2S_FRAMES       AUDIO_I2S_FRAMES    /**< Total de tramas estéreo del buffer DMA de I2S */
#define HALF_FRAMES      (I2S_FRAMES / 2u)   /**< Tramas estéreo por cada mitad del buffer ping-pong I2S */
/** @} */

/** @name Asignación de pines de LEDs en el Puerto D (STM32F4 Discovery)
 *  @{
 */
#define LED_GREEN   12 /**< Pin PD12: LED verde */
#define LED_ORANGE  13 /**< Pin PD13: LED naranja */
#define LED_RED     14 /**< Pin PD14: LED rojo */
#define LED_BLUE    15 /**< Pin PD15: LED azul */
/** @} */

/** @def OUT_PER_BLOCK
 *  @brief Número de muestras producidas a 8,333 Hz tras diezmar un bloque ADC (`240 / 12 = 20`). */
#define OUT_PER_BLOCK    (AUDIO_ADC_BLOCK / 12u)

static uint16_t s_adc_buf[2u * AUDIO_ADC_BLOCK]; /**< Buffer circular ping-pong de captura ADC */
static int16_t  s_i2s_buf[2u * I2S_FRAMES];      /**< Buffer circular estéreo de salida I2S */

static int16_t  s_fifo[FIFO_SIZE];               /**< Almacenamiento del buffer circular FIFO */
static uint32_t s_wr = 0u;                       /**< Índice acumulado de escritura en el FIFO */
static uint32_t s_rd = 0u;                       /**< Índice acumulado de lectura en el FIFO */
static uint8_t  s_prefilled = 0u;                /**< Bandera de prellenado inicial alcanzado */

static float    s_fir_out[OUT_PER_BLOCK];        /**< Salidas diezmadas filtradas por el FIR */
static float    s_pick_out[OUT_PER_BLOCK];       /**< Salidas diezmadas crudas (sin FIR) */

static float    s_dc_x1 = 0.0f;                  /**< Registro de entrada previa x[n-1] del filtro DC */
static float    s_dc_y1 = 0.0f;                  /**< Registro de salida previa y[n-1] del filtro DC */
static volatile uint8_t s_mode = MODE_NOFIR;     /**< Modo de procesamiento activo */
static echo_t   s_echo;                          /**< Instancia del efecto de eco */
static reverb_t s_reverb;                        /**< Instancia del efecto de reverberación */
static uint32_t s_tick = 0u;                     /**< Contador de bloques ADC procesados (base de tiempo) */
static uint32_t s_err_hold  = 0u;                /**< Temporizador de retención visual del LED azul */
static uint32_t s_ovld_hold = 0u;                /**< Temporizador de retención visual del LED rojo */

/** @name Variables globales de telemetría para inspección en tiempo real (Live Watch)
 *  @{
 */
volatile uint32_t g_cyc_last  = 0u; /**< Ciclos de CPU empleados en el último bloque */
volatile uint32_t g_cyc_max   = 0u; /**< Máximo histórico de ciclos empleados por bloque */
volatile uint32_t g_load_pct  = 0u; /**< Porcentaje de carga de CPU del último bloque */
volatile uint32_t g_load_max  = 0u; /**< Porcentaje máximo de carga de CPU registrado */
volatile uint32_t g_underruns = 0u; /**< Contador de vaciados del FIFO */
volatile uint32_t g_overruns  = 0u; /**< Contador de desbordamientos del FIFO */
volatile uint32_t g_mode      = 0u; /**< Reflejo global del modo activo (0..4) */
/** @} */

/**
 * @brief Configura TIM2 como generador de disparo TRGO para el muestreo del ADC.
 */
static void tim2_adc_trigger_init(void)
{
    TIM2->CR1  = 0u;
    TIM2->DIER = 0u;
    TIM2->PSC  = 0u;
    TIM2->ARR  = (AUDIO_TIM2_CLK_HZ / AUDIO_ADC_FS_HZ) - 1u;
    TIM2->CR2  = (TIM2->CR2 & ~TIM_CR2_MMS) | TIM_CR2_MMS_1;   /* update -> TRGO */
    TIM2->CNT  = 0u;
    TIM2->EGR  = TIM_EGR_UG;
    TIM2->SR   = 0u;
}

/**
 * @brief Habilita el contador de ciclos `DWT->CYCCNT` del núcleo ARM Cortex-M4.
 */
static void cyccnt_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}

/**
 * @brief Señaliza un error de flujo FIFO encendiendo el LED azul durante ~1 segundo.
 */
static void flag_error(void)
{
    gpio_setPin(D, LED_BLUE);
    s_err_hold = 400u;                               /* ~1 s a 416 bloques/s */
}

/**
 * @brief Devuelve el número de muestras almacenadas actualmente en el FIFO.
 * @return Cantidad de muestras disponibles en el FIFO.
 */
static uint32_t fifo_count(void)
{
    return (s_wr - s_rd) & 0xFFFFu;
}

/**
 * @brief Inserta una muestra PCM en el FIFO o registra un overrun si está lleno.
 * @param[in] v Muestra PCM de 16 bits con signo.
 */
static void fifo_push(int16_t v)
{
    if (fifo_count() >= (FIFO_SIZE - 1u))
    {
        g_overruns++;
        flag_error();
        return;
    }
    s_fifo[s_wr & FIFO_MASK] = v;
    s_wr++;
}

/**
 * @brief Compresor/limitador suave continuo en el umbral `LIM_KNEE`.
 * @param[in] x Muestra normalizada de entrada.
 * @return Muestra comprimida dentro de `(-1.0, 1.0)`.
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
 * @brief Procesa una muestra a 8,333 Hz (bloqueo DC, efectos, ganancia, limitador y FIFO).
 * @param[in] x    Muestra de entrada normalizada.
 * @param[in] mode Modo de procesamiento activo (`0..4`).
 */
static void output_sample(float x, uint32_t mode)
{
    float y = x - s_dc_x1 + 0.995f * s_dc_y1;        /* fc ~ 6.6 Hz */
    s_dc_x1 = x;
    s_dc_y1 = y;

    /* Eco y reverb corren siempre para tener sus líneas de retardo al día; el modo solo
     * elige qué salida se usa. El reverb recibe la salida del eco si el eco está activo. */
    uint32_t use_echo = (mode == MODE_ECHO) || (mode == MODE_ECHO_REV);
    uint32_t use_rev  = (mode == MODE_REVERB) || (mode == MODE_ECHO_REV);

    float e   = echo_process(&s_echo, y);
    float rin = use_echo ? e : y;
    float r   = reverb_process(&s_reverb, rin);

    float out    = use_rev ? r : (use_echo ? e : y);
    float makeup = MAKEUP_BYPASS;
    if      (mode == MODE_ECHO)     { makeup = MAKEUP_ECHO; }
    else if (mode == MODE_REVERB)   { makeup = MAKEUP_REVERB; }
    else if (mode == MODE_ECHO_REV) { makeup = MAKEUP_ECHO_REVERB; }

    out = soft_limit(out * OUT_GAIN * makeup) * 32767.0f;
    if (out >  32767.0f) { out =  32767.0f; }
    if (out < -32767.0f) { out = -32767.0f; }

    fifo_push((int16_t)out);
}

/**
 * @brief Ejecuta el filtrado FIR en bloques y procesa las muestras diezmadas según el modo.
 * @param[in] blk Puntero al bloque de muestras crudas del ADC.
 */
static void process_block(const uint16_t *blk)
{
    uint32_t n = firf_process_block(blk, AUDIO_ADC_BLOCK, s_fir_out, s_pick_out);

    uint32_t mode = s_mode;

    for (uint32_t j = 0u; j < n; j++)
    {
        output_sample((mode == MODE_NOFIR) ? s_pick_out[j] : s_fir_out[j], mode);
    }
}

/**
 * @brief Envuelve `process_block()` midiendo ciclos de CPU mediante `DWT->CYCCNT`.
 * @details Actualiza las métricas globales `g_cyc_*` y `g_load_*`. Si el tiempo excede
 *          @ref BLOCK_CYCLES, enciende el LED rojo de sobrecarga durante ~1 segundo.
 *
 * @param[in] blk Puntero al bloque de muestras crudas del ADC.
 */
static void process_block_timed(const uint16_t *blk)
{
    uint32_t t0 = DWT->CYCCNT;
    process_block(blk);
    uint32_t dt = DWT->CYCCNT - t0;

    g_cyc_last = dt;
    if (dt > g_cyc_max) { g_cyc_max = dt; }
    g_load_pct = (dt * 100u) / BLOCK_CYCLES;
    g_load_max = (g_cyc_max * 100u) / BLOCK_CYCLES;

    if (dt > BLOCK_CYCLES)
    {
        gpio_setPin(D, LED_RED);
        s_ovld_hold = 400u;
    }
}

/**
 * @brief Extrae tramas estéreo del FIFO para rellenar el buffer DMA de I2S.
 * @param[out] dst    Buffer destino intercalado (`L, R`).
 * @param[in]  frames Cantidad de tramas estéreo a extraer.
 */
static void pull_frames(int16_t *dst, uint32_t frames)
{
    if ((s_prefilled == 0u) && (fifo_count() >= PREFILL))
    {
        s_prefilled = 1u;
    }

    for (uint32_t i = 0u; i < frames; i++)
    {
        int16_t v = 0;

        if (s_prefilled != 0u)
        {
            if (fifo_count() > 0u)
            {
                v = s_fifo[s_rd & FIFO_MASK];
                s_rd++;
            }
            else
            {
                s_prefilled = 0u;
                g_underruns++;
                flag_error();
            }
        }
        dst[2u * i]      = v;
        dst[2u * i + 1u] = v;
    }
}

/**
 * @brief Actualiza `g_mode` y el LED naranja según si el modo `0` (`SIN FIR`) está activo.
 */
static void show_mode(void)
{
    uint32_t mode = s_mode;
    g_mode = mode;

    if (mode == MODE_NOFIR) { gpio_setPin(D, LED_ORANGE); } else { gpio_clearPin(D, LED_ORANGE); }
}

/**
 * @brief Modula el parpadeo del LED verde para indicar visualmente el número de modo activo (`1..4`).
 */
static void blink_mode(void)
{
    uint32_t mode  = s_mode;
    uint32_t phase = s_tick % 500u;                  /* ~1.2 s a 416 bloques/s */
    uint32_t off   = 0u;

    if ((mode != MODE_NOFIR) && (phase < (mode * 60u)) && ((phase % 60u) < 25u))
    {
        off = 1u;
    }
    if (off != 0u) { gpio_clearPin(D, LED_GREEN); } else { gpio_setPin(D, LED_GREEN); }
}

/**
 * @brief Punto de entrada principal: inicializa periféricos y ejecuta el lazo de polling en tiempo real.
 * @return Nunca retorna (bucle infinito).
 */
int main(void)
{
    gpio_initPort(D);
    gpio_initPort(A);
    gpio_setPinMode(A, 0, 0);                        /* botón azul de usuario */
    gpio_setPinMode(D, LED_GREEN, 1);
    gpio_setPinMode(D, LED_ORANGE, 1);
    gpio_setPinMode(D, LED_RED, 1);
    gpio_setPinMode(D, LED_BLUE, 1);
    gpio_clearPin(D, LED_GREEN);
    gpio_clearPin(D, LED_ORANGE);
    gpio_clearPin(D, LED_RED);
    gpio_clearPin(D, LED_BLUE);
    gpio_setPin(D, LED_ORANGE);                      /* arranque */

    cyccnt_init();
    firf_init();
    echo_init(&s_echo, FIR_FS_OUT_HZ, AUDIO_ECHO_DELAY_MS, AUDIO_ECHO_LEVEL, AUDIO_ECHO_FEEDBACK);
    reverb_init(&s_reverb, FIR_FS_OUT_HZ, AUDIO_REVERB_DELAY_MS, AUDIO_REVERB_G);

    timer_init(TIM_2);                               /* retardos del códec */
    jack_init();
    gpio_clearPin(D, LED_ORANGE);
    gpio_setPin(D, LED_GREEN);                       /* jack listo */

    /* Salida: I2S3 + DMA circular, empieza en silencio, sin interrupciones */
    i2s_pll_init();
    i2s_init();
    i2s_configDMA((uint16_t *)(void *)s_i2s_buf, (uint16_t)(2u * I2S_FRAMES));
    DMA1->HIFCR = DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTCIF5 | DMA_HIFCR_CTEIF5 |
                  DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
    i2s_startDMA();

    /* Entrada: TIM2 -> ADC1 (PA1) -> DMA2 Stream 0, buffer circular de 2 bloques */
    tim2_adc_trigger_init();
    mic_initDMA(adc1, (uint8_t)AUDIO_MIC_CHANNEL, A, 1, s_adc_buf, (uint16_t)AUDIO_ADC_BLOCK);
    mic_startDMA(adc1);

    uint32_t idle       = 0u;
    uint8_t  got_block  = 0u;
    uint32_t btn_stable = 0u;
    uint8_t  btn_state  = 0u;

    while (1)
    {
        uint32_t n = 0u;

        if (mic_isHalfReady())
        {
            process_block_timed(&s_adc_buf[0]);
            n++;
        }
        if (mic_isFullReady())
        {
            process_block_timed(&s_adc_buf[AUDIO_ADC_BLOCK]);
            n++;
        }

        uint32_t isr = DMA1->HISR;
        if ((isr & DMA_HISR_HTIF5) != 0u)
        {
            DMA1->HIFCR = DMA_HIFCR_CHTIF5;
            pull_frames(&s_i2s_buf[0], HALF_FRAMES);
        }
        if ((isr & DMA_HISR_TCIF5) != 0u)
        {
            DMA1->HIFCR = DMA_HIFCR_CTCIF5;
            pull_frames(&s_i2s_buf[2u * HALF_FRAMES], HALF_FRAMES);
        }

        if (n == 0u)
        {
            if ((got_block == 0u) && (++idle > 300000u))
            {
                gpio_setPin(D, LED_BLUE);            /* el ADC nunca entregó un bloque */
            }
            continue;
        }

        if (got_block == 0u)
        {
            got_block = 1u;
            gpio_clearPin(D, LED_BLUE);
            show_mode();
        }

        s_tick += n;
        blink_mode();

        if (s_err_hold > 0u)
        {
            s_err_hold = (s_err_hold > n) ? (s_err_hold - n) : 0u;
            if (s_err_hold == 0u) { gpio_clearPin(D, LED_BLUE); }
        }
        if (s_ovld_hold > 0u)
        {
            s_ovld_hold = (s_ovld_hold > n) ? (s_ovld_hold - n) : 0u;
            if (s_ovld_hold == 0u) { gpio_clearPin(D, LED_RED); }
        }

        /* Botón con antirrebote (~8 bloques ADC = ~20 ms) */
        uint8_t raw = gpio_readPin(A, 0);
        if (raw == btn_state)
        {
            btn_stable = 0u;
        }
        else if (++btn_stable >= 8u)
        {
            btn_state  = raw;
            btn_stable = 0u;
            if (btn_state != 0u)
            {
                s_mode = (uint8_t)((s_mode + 1u) % MODE_COUNT);
                show_mode();
            }
        }
    }
}

/** @brief Stub requerido por el runtime C (`libc`) al enlazar sin biblioteca estándar completa. */
void _init(void) { }

/** @brief Stub requerido por el runtime C (`libc`) al enlazar sin biblioteca estándar completa. */
void _fini(void) { }