/**
 * @file main_tone_test.c
 * @brief Prueba unitaria de salida de audio con generador de tonos (beeps) y efectos de eco/reverb.
 * @details Aísla y valida exclusivamente la cadena de salida (`Síntesis DDS -> Eco/Reverb -> I2S3 + DMA1 -> Códec CS43L22 -> Jack`),
 *          sin emplear ADC, filtro FIR ni interrupciones del NVIC (atención DMA por polling).
 *          Genera un tono sinusoidal de 440 Hz durante 150 ms cada 1 segundo con envolvente trapezoidal
 *          para apreciar claramente las colas de decaimiento del eco y la reverberación.
 *
 *          **Compilación:** `make clean && make MAIN=main_tone_test && make flash MAIN=main_tone_test`
 *
 *          **Modos (Botón azul PA0):** `BYPASS -> ECHO -> REVERB -> ECHO+REVERB`
 *
 *          **LEDs (Puerto D):**
 *          - Verde (`PD12`): Latido de ejecución (~1 parpadeo/s).
 *          - Naranja (`PD13`): Efecto de eco activo.
 *          - Rojo (`PD14`): Efecto de reverberación activo.
 *          - Azul (`PD15`): Subdesbordamiento / retraso en polling (se perdieron ambas mitades DMA).
 */

#include <stdint.h>
#include "stm32f4xx.h"
#include "GPIO.h"
#include "I2C.h"
#include "CS43L22.h"
#include "I2S.h"
#include "DMA.h"
#include "Jack.h"
#include "Timer.h"
#include "echo.h"
#include "reverb.h"

/** @name Parámetros de síntesis del tono de prueba (Fs = 8,333.33 Hz)
 *  @{
 */
#define TONE_FS_HZ        8333u  /**< Frecuencia de muestreo I2S en Hz */
#define TONE_FREQ_HZ      440u   /**< Frecuencia fundamental del tono (La4 = 440 Hz) */
#define TONE_AMPLITUDE    0.6f   /**< Amplitud pico normalizada del tono */
#define SINE_TABLE_SIZE   64u    /**< Resolución de la tabla de búsqueda (LUT) sinusoidal */
/** @} */

/** @name Parámetros de envolvente temporal del beep
 *  @{
 */
#define BEEP_ON_SAMPLES   1250u  /**< Duración activa del tono en muestras (~150 ms) */
#define BEEP_PERIOD       8333u  /**< Periodo total de repetición del beep en muestras (1.0 s) */
#define BEEP_RAMP         40u    /**< Duración de rampa de ataque y liberación (~5 ms) para evitar clics */
/** @} */

/** @name Parámetros de configuración de eco y reverberación
 *  @{
 */
#define ECHO_DELAY_MS     300u   /**< Retardo del eco en milisegundos */
#define ECHO_LEVEL        0.5f   /**< Nivel de mezcla del eco */
#define ECHO_FEEDBACK     0.4f   /**< Realimentación del eco */
#define REVERB_DELAY_MS   35u    /**< Retardo del filtro peine de reverberación en ms */
#define REVERB_GAIN       0.65f  /**< Ganancia de realimentación de la reverberación */
/** @} */

/** @name Ganancias de compensación por modo
 *  @{
 */
#define GAIN_BYPASS       1.0f   /**< Ganancia en modo directo */
#define GAIN_ECHO         1.8f   /**< Compensación en modo eco */
#define GAIN_REVERB       2.0f   /**< Compensación en modo reverberación */
#define GAIN_ECHO_REVERB  3.0f   /**< Compensación en modo eco + reverberación */
/** @} */

/** @name Parámetros de buffer DMA y LEDs de diagnóstico
 *  @{
 */
#define I2S_FRAMES        64u               /**< Total de tramas estéreo en el buffer DMA circular */
#define HALF_FRAMES       (I2S_FRAMES / 2u) /**< Tramas por cada mitad del buffer ping-pong */
#define LED_GREEN         12                /**< Pin PD12: LED verde */
#define LED_ORANGE        13                /**< Pin PD13: LED naranja */
#define LED_RED           14                /**< Pin PD14: LED rojo */
#define LED_BLUE          15                /**< Pin PD15: LED azul */
/** @} */

/**
 * @enum tone_mode_t
 * @brief Modos de enrutamiento de efectos codificados por bits (`bit 0 = eco`, `bit 1 = reverb`).
 */
typedef enum
{
    MODE_BYPASS = 0, /**< Sin efectos (señal directa) */
    MODE_ECHO   = 1, /**< Solo eco activo */
    MODE_REVERB = 2, /**< Solo reverberación activa */
    MODE_BOTH   = 3  /**< Eco y reverberación en serie */
} tone_mode_t;

static int16_t     s_i2s_buf[2u * I2S_FRAMES]; /**< Buffer circular estéreo para DMA1 Stream 5 */
static echo_t      s_echo;                     /**< Instancia del procesador de eco */
static reverb_t    s_reverb;                   /**< Instancia del procesador de reverberación */
static tone_mode_t s_mode   = MODE_BYPASS;     /**< Modo de prueba activo */

static uint32_t    s_phase  = 0u;              /**< Acumulador de fase de punto fijo 16.16 para DDS */
static uint32_t    s_sample = 0u;              /**< Contador de muestras dentro del periodo de 1 s */

/** @brief Tabla de búsqueda (LUT) de un ciclo de onda senoidal codificada en 16 bits sin signo (offset 32768). */
static const uint16_t sine_table[SINE_TABLE_SIZE] = {
    32768, 35990, 39160, 42248, 45225, 48064, 50740, 53228,
    55506, 57553, 59351, 60884, 62139, 63106, 63777, 64148,
    64217, 63986, 63460, 62645, 61552, 60194, 58586, 56746,
    54694, 52452, 50044, 47495, 44832, 42080, 39268, 36423,
    33573, 30747, 27973, 25278, 22690, 20233, 17934, 15815,
    13897, 12198, 10733, 9514,  8550,  7846,  7404,  7218,
    7288,  7610,  8178,  8986,  10025, 11285, 12754, 14419,
    16265, 18275, 20432, 22717, 25111, 27595, 30148, 32750
};

/**
 * @brief Configura los 4 LEDs del Puerto D como salidas digitales y los apaga.
 */
static void leds_init(void)
{
    gpio_setPinMode(D, LED_GREEN, 1);
    gpio_setPinMode(D, LED_ORANGE, 1);
    gpio_setPinMode(D, LED_RED, 1);
    gpio_setPinMode(D, LED_BLUE, 1);
    gpio_clearPin(D, LED_GREEN);
    gpio_clearPin(D, LED_ORANGE);
    gpio_clearPin(D, LED_RED);
    gpio_clearPin(D, LED_BLUE);
}

/**
 * @brief Refleja el modo de efectos activo encendiendo los LEDs naranja (eco) y/o rojo (reverb).
 * @param[in] m Modo activo (@ref tone_mode_t).
 */
static void leds_show_mode(tone_mode_t m)
{
    if (((unsigned)m & 1u) != 0u) { gpio_setPin(D, LED_ORANGE); } else { gpio_clearPin(D, LED_ORANGE); }
    if (((unsigned)m & 2u) != 0u) { gpio_setPin(D, LED_RED); }    else { gpio_clearPin(D, LED_RED); }
}

/**
 * @brief Genera la siguiente muestra del tono sinusoidal pulsado (beep) mediante síntesis DDS.
 * @details Aplica una ventana trapezoidal de subida y bajada de longitud @ref BEEP_RAMP
 *          durante los primeros @ref BEEP_ON_SAMPLES y devuelve `0.0f` el resto del periodo.
 *
 * @return Muestra sintetizada en el rango `[-TONE_AMPLITUDE, +TONE_AMPLITUDE]`.
 */
static float tone_next(void)
{
    const uint32_t step = (TONE_FREQ_HZ * SINE_TABLE_SIZE * 65536u) / TONE_FS_HZ;
    float s = 0.0f;

    if (s_sample < BEEP_ON_SAMPLES)
    {
        uint32_t idx = (s_phase >> 16) % SINE_TABLE_SIZE;
        s = ((float)sine_table[idx] - 32768.0f) * (1.0f / 32768.0f);

        float env = 1.0f;
        if (s_sample < BEEP_RAMP)
        {
            env = (float)s_sample * (1.0f / (float)BEEP_RAMP);
        }
        else if (s_sample > (BEEP_ON_SAMPLES - BEEP_RAMP))
        {
            env = (float)(BEEP_ON_SAMPLES - s_sample) * (1.0f / (float)BEEP_RAMP);
        }
        s *= env * TONE_AMPLITUDE;
        s_phase += step;
    }
    else
    {
        s_phase = 0u;                    /* cada beep empieza en fase 0 */
    }

    s_sample++;
    if (s_sample >= BEEP_PERIOD)
    {
        s_sample = 0u;
    }
    return s;
}

/**
 * @brief Sintetiza, procesa con efectos y escribe `frames` tramas estéreo en el buffer destino.
 * @param[out] dst    Puntero al buffer destino intercalado (`L, R`).
 * @param[in]  frames Cantidad de tramas estéreo a generar.
 */
static void fill_frames(int16_t *dst, uint32_t frames)
{
    tone_mode_t mode = s_mode;
    float makeup;

    switch (mode)
    {
        case MODE_ECHO:   makeup = GAIN_ECHO;        break;
        case MODE_REVERB: makeup = GAIN_REVERB;      break;
        case MODE_BOTH:   makeup = GAIN_ECHO_REVERB; break;
        default:          makeup = GAIN_BYPASS;      break;
    }

    for (uint32_t i = 0u; i < frames; i++)
    {
        float x = tone_next();

        /* Las dos líneas de retardo corren siempre, así están al día al cambiar de modo */
        float e   = echo_process(&s_echo, x);
        float rin = (((unsigned)mode & 1u) != 0u) ? e : x;
        float r   = reverb_process(&s_reverb, rin);

        float out = (((unsigned)mode & 2u) != 0u) ? r : ((((unsigned)mode & 1u) != 0u) ? e : x);

        out *= makeup * 32767.0f;
        if (out >  32767.0f) { out =  32767.0f; }
        if (out < -32767.0f) { out = -32767.0f; }

        int16_t v = (int16_t)out;
        dst[2u * i]      = v;
        dst[2u * i + 1u] = v;
    }
}

/**
 * @brief Punto de entrada de la prueba de tono: inicializa el códec CS43L22, I2S3 y DMA1.
 * @return Nunca retorna (bucle infinito).
 */
int main(void)
{
    /* 1. GPIO + LEDs; PA0 (botón azul de usuario) como entrada */
    gpio_initPort(D);
    gpio_initPort(A);
    gpio_setPinMode(A, 0, 0);
    leds_init();
    gpio_setPin(D, LED_ORANGE);              /* Naranja: main arrancó */

    /* 2. Timer de retardos (lo usa el códec) y jack (I2C + CS43L22) */
    timer_init(TIM_2);
    jack_init();
    gpio_clearPin(D, LED_ORANGE);
    gpio_setPin(D, LED_GREEN);               /* Verde: jack listo */

    /* 3. Efectos */
    echo_init(&s_echo, TONE_FS_HZ, ECHO_DELAY_MS, ECHO_LEVEL, ECHO_FEEDBACK);
    reverb_init(&s_reverb, TONE_FS_HZ, REVERB_DELAY_MS, REVERB_GAIN);

    /* 4. Buffer inicial lleno con el primer tramo (antes de arrancar el DMA) */
    fill_frames(&s_i2s_buf[0],                  HALF_FRAMES);
    fill_frames(&s_i2s_buf[2u * HALF_FRAMES],   HALF_FRAMES);

    /* 5. I2S + DMA (sin interrupciones: se atiende por polling) */
    i2s_pll_init();
    i2s_init();
    i2s_configDMA((uint16_t *)(void *)s_i2s_buf, (uint16_t)(2u * I2S_FRAMES));
    DMA1->HIFCR = DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTCIF5 | DMA_HIFCR_CTEIF5 |
                  DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
    i2s_startDMA();

    gpio_clearPin(D, LED_GREEN);
    leds_show_mode(s_mode);

    uint32_t blocks     = 0u;
    uint32_t btn_stable = 0u;
    uint8_t  btn_state  = 0u;

    while (1)
    {
        uint32_t isr = DMA1->HISR;
        uint8_t  ht  = ((isr & DMA_HISR_HTIF5) != 0u) ? 1u : 0u;
        uint8_t  tc  = ((isr & DMA_HISR_TCIF5) != 0u) ? 1u : 0u;

        if ((ht == 0u) && (tc == 0u))
        {
            continue;                        /* nada nuevo */
        }

        if ((ht != 0u) && (tc != 0u))
        {
            gpio_setPin(D, LED_BLUE);        /* llegamos tarde: se perdió una mitad */
        }

        if (ht != 0u)
        {
            DMA1->HIFCR = DMA_HIFCR_CHTIF5;
            fill_frames(&s_i2s_buf[0], HALF_FRAMES);          /* ya se transmitió la 1a mitad */
            blocks++;
        }
        if (tc != 0u)
        {
            DMA1->HIFCR = DMA_HIFCR_CTCIF5;
            fill_frames(&s_i2s_buf[2u * HALF_FRAMES], HALF_FRAMES);   /* ya se transmitió la 2a */
            blocks++;
        }

        /* Botón con antirrebote (~8 bloques = ~30 ms) */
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
                s_mode = (tone_mode_t)(((unsigned)s_mode + 1u) & 3u);
                leds_show_mode(s_mode);
            }
        }

        /* Latido: verde cada 128 bloques (~0.5 s) */
        if ((blocks & 0x7Fu) == 0u)
        {
            gpio_togglePin(D, LED_GREEN);
        }
    }
}

/** @brief Stub requerido por el runtime C (`libc`) al enlazar sin biblioteca estándar completa. */
void _init(void) { }

/** @brief Stub requerido por el runtime C (`libc`) al enlazar sin biblioteca estándar completa. */
void _fini(void) { }