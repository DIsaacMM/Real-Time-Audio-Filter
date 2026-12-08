/**
 * @file main_tone_test.c
 * @brief Prueba de SALIDA con efectos: tono (beeps) -> eco / reverb -> I2S3 + DMA -> jack.
 *
 * No usa ADC, FIR ni TIM2 como trigger: solo valida I2S + CS43L22 + DMA + echo.c + reverb.c.
 * El tono suena como un "beep" corto cada 1 s para que se escuche la cola del eco y del reverb
 * (con un tono continuo los efectos no se notan).
 *
 * Compilar:  make clean && make MAIN=main_tone_test && make flash MAIN=main_tone_test
 *
 * Boton azul de usuario (PA0): cambia de modo
 *     BYPASS -> ECHO -> REVERB -> ECHO+REVERB -> BYPASS ...
 *
 * LEDs en operacion normal:
 *     verde   (PD12): latido (parpadea ~1 vez por segundo si el lazo corre)
 *     naranja (PD13): eco activo
 *     rojo    (PD14): reverb activo
 *     azul    (PD15): ERROR: el lazo llego tarde y el DMA ya habia pasado a la otra mitad
 * Arranque: naranja = iniciando, verde = jack listo, luego empieza el audio.
 *
 * El DMA se atiende por POLLING de banderas (sin interrupciones), asi esta prueba no depende
 * del NVIC ni de DMA1_Stream5_IRQHandler.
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

/* --- Parametros de audio (deben coincidir con I2S.c: 32 MHz / (256*15) = 8333.33 Hz) --- */
#define TONE_FS_HZ        8333u
#define TONE_FREQ_HZ      440u
#define TONE_AMPLITUDE    0.6f
#define SINE_TABLE_SIZE   64u

/* Beep: ON_SAMPLES encendido de cada PERIOD_SAMPLES (150 ms de cada 1 s) */
#define BEEP_ON_SAMPLES   1250u
#define BEEP_PERIOD       8333u
#define BEEP_RAMP         40u            /* rampa de subida/bajada (~5 ms) contra clics */

/* --- Efectos (mismos valores que audio_chain.h) --- */
#define ECHO_DELAY_MS     300u
#define ECHO_LEVEL        0.5f
#define ECHO_FEEDBACK     0.4f
#define REVERB_DELAY_MS   35u
#define REVERB_GAIN       0.65f

/* Ganancia de compensacion por modo (los efectos bajan el nivel con out_gain) */
#define GAIN_BYPASS       1.0f
#define GAIN_ECHO         1.8f
#define GAIN_REVERB       2.0f
#define GAIN_ECHO_REVERB  3.0f

/* --- Buffer del DMA: 64 tramas estereo (L,R,L,R...) = 128 int16, circular --- */
#define I2S_FRAMES        64u
#define HALF_FRAMES       (I2S_FRAMES / 2u)

#define LED_GREEN   12
#define LED_ORANGE  13
#define LED_RED     14
#define LED_BLUE    15

typedef enum
{
    MODE_BYPASS = 0,
    MODE_ECHO   = 1,
    MODE_REVERB = 2,
    MODE_BOTH   = 3
} tone_mode_t;

static int16_t   s_i2s_buf[2u * I2S_FRAMES];
static echo_t    s_echo;
static reverb_t  s_reverb;
static tone_mode_t s_mode = MODE_BYPASS;

static uint32_t  s_phase  = 0u;          /* acumulador de fase 16.16 sobre la tabla */
static uint32_t  s_sample = 0u;          /* posicion dentro del periodo del beep */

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

static void leds_show_mode(tone_mode_t m)
{
    if (((unsigned)m & 1u) != 0u) { gpio_setPin(D, LED_ORANGE); } else { gpio_clearPin(D, LED_ORANGE); }
    if (((unsigned)m & 2u) != 0u) { gpio_setPin(D, LED_RED); }    else { gpio_clearPin(D, LED_RED); }
}

/* Siguiente muestra del tono (-1..1) con envolvente de beep. */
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

/* Llena 'frames' tramas estereo: tono -> efectos -> int16 (misma muestra en L y R). */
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

        /* Las dos lineas de retardo corren siempre, asi estan al dia al cambiar de modo */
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

int main(void)
{
    /* 1. GPIO + LEDs; PA0 (boton azul de usuario) como entrada */
    gpio_initPort(D);
    gpio_initPort(A);
    gpio_setPinMode(A, 0, 0);
    leds_init();
    gpio_setPin(D, LED_ORANGE);              /* Naranja: main arranco */

    /* 2. Timer de retardos (lo usa el codec) y jack (I2C + CS43L22) */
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
            gpio_setPin(D, LED_BLUE);        /* llegamos tarde: se perdio una mitad */
        }

        if (ht != 0u)
        {
            DMA1->HIFCR = DMA_HIFCR_CHTIF5;
            fill_frames(&s_i2s_buf[0], HALF_FRAMES);          /* ya se transmitio la 1a mitad */
            blocks++;
        }
        if (tc != 0u)
        {
            DMA1->HIFCR = DMA_HIFCR_CTCIF5;
            fill_frames(&s_i2s_buf[2u * HALF_FRAMES], HALF_FRAMES);   /* ya se transmitio la 2a */
            blocks++;
        }

        /* Boton con antirrebote (~8 bloques = ~30 ms) */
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

void _init(void) { }
void _fini(void) { }