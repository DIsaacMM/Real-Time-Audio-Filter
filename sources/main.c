/**
 * @file main.c
 * @brief Mic -> (FIR) -> bloqueo DC -> eco/reverb -> jack, con medicion de carga de CPU.
 *
 * Boton azul de usuario (PA0): cambia de modo en ciclo
 *     0 SIN FIR   diezmado crudo (PICK), sin efectos
 *     1 BYPASS    FIR 21 + 61 taps (fir_fast.c), sin efectos
 *     2 ECO       FIR + eco
 *     3 REVERB    FIR + reverb
 *     4 ECO+REV   FIR + eco + reverb (en serie)
 *     y vuelve a 0.
 * El FIR, el eco y el reverb corren SIEMPRE (sus historiales se alimentan en todos los modos),
 * asi no hay clics ni transitorios al cambiar y la medicion de carga es la del peor caso.
 *
 * Medicion de carga (contador de ciclos DWT->CYCCNT del Cortex-M4):
 *     Cada bloque del ADC son 240 muestras a 100 kHz = 2.4 ms = 38400 ciclos a 16 MHz.
 *     Variables globales para mirar en el depurador (Live Watch):
 *         g_cyc_last / g_cyc_max   ciclos del ultimo bloque / maximo
 *         g_load_pct / g_load_max  carga en % (100 = limite)
 *         g_underruns / g_overruns vaciados / desbordes del FIFO hacia el I2S
 *         g_mode                   modo actual (0..4)
 *
 * LEDs:
 *     verde   (PD12): audio corriendo. En modos 1..4 se apaga brevemente tantas veces como
 *                     el numero de modo (1 = una vez, 2 = dos, ...) cada ~1.2 s
 *     naranja (PD13): modo 0 (SIN FIR)
 *     rojo    (PD14): SOBRECARGA: un bloque tardo mas de 2.4 ms (~1 s encendido)
 *     azul    (PD15): FIFO vacio/lleno o el ADC no entrega bloques (~1 s encendido)
 *
 * El I2S se atiende por POLLING de banderas del DMA (sin interrupciones).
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
#include "audio_chain.h"   /* parametros AUDIO_ECHO_* / AUDIO_REVERB_* */
#include "fir_coefs.h"      /* FIR_FS_OUT_HZ */
#include "audio_app.h"      /* solo para las macros AUDIO_ADC_* y AUDIO_I2S_FRAMES */

#define CPU_HZ           16000000u
#define BLOCK_CYCLES     ((CPU_HZ / AUDIO_ADC_FS_HZ) * AUDIO_ADC_BLOCK)   /* 160 * 240 = 38400 */

#define OUT_GAIN         AUDIO_DEFAULT_GAIN

/* Modos (boton de usuario, en ciclo) */
#define MODE_NOFIR       0u
#define MODE_BYPASS      1u
#define MODE_ECHO        2u
#define MODE_REVERB      3u
#define MODE_ECHO_REV    4u
#define MODE_COUNT       5u

/* Ganancia de compensacion por modo (igual que audio_chain.c) */
#define MAKEUP_BYPASS       1.0f
#define MAKEUP_ECHO         1.8f
#define MAKEUP_REVERB       2.0f
#define MAKEUP_ECHO_REVERB  3.0f
#define LIM_KNEE         0.6f                /* limitador suave, igual que audio_chain.c */

#define FIFO_SIZE        256u                /* potencia de 2 */
#define FIFO_MASK        (FIFO_SIZE - 1u)
#define PREFILL          96u

#define I2S_FRAMES       AUDIO_I2S_FRAMES
#define HALF_FRAMES      (I2S_FRAMES / 2u)

#define LED_GREEN   12
#define LED_ORANGE  13
#define LED_RED     14
#define LED_BLUE    15

static uint16_t s_adc_buf[2u * AUDIO_ADC_BLOCK];
static int16_t  s_i2s_buf[2u * I2S_FRAMES];

static int16_t  s_fifo[FIFO_SIZE];
static uint32_t s_wr = 0u, s_rd = 0u;
static uint8_t  s_prefilled = 0u;

#define OUT_PER_BLOCK    (AUDIO_ADC_BLOCK / 12u)   /* 240 / 12 = 20 salidas a 8333 Hz por bloque */
static float        s_fir_out[OUT_PER_BLOCK];
static float        s_pick_out[OUT_PER_BLOCK];

static float    s_dc_x1 = 0.0f;
static float    s_dc_y1 = 0.0f;
static volatile uint8_t s_mode = MODE_NOFIR;
static echo_t    s_echo;
static reverb_t  s_reverb;
static uint32_t  s_tick = 0u;
static uint32_t s_err_hold  = 0u;
static uint32_t s_ovld_hold = 0u;

volatile uint32_t g_cyc_last  = 0u;
volatile uint32_t g_cyc_max   = 0u;
volatile uint32_t g_load_pct  = 0u;
volatile uint32_t g_load_max  = 0u;
volatile uint32_t g_underruns = 0u;
volatile uint32_t g_overruns  = 0u;
volatile uint32_t g_mode      = 0u;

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

static void cyccnt_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}

static void flag_error(void)
{
    gpio_setPin(D, LED_BLUE);
    s_err_hold = 400u;                               /* ~1 s a 416 bloques/s */
}

static uint32_t fifo_count(void)
{
    return (s_wr - s_rd) & 0xFFFFu;
}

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

/* Limitador suave: lineal hasta LIM_KNEE y despues comprime hacia 1.0 (igual que audio_chain.c) */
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

/* Una muestra a 8333 Hz: bloqueo de DC -> eco -> reverb -> ganancia -> limitador -> FIFO */
static void output_sample(float x, uint32_t mode)
{
    float y = x - s_dc_x1 + 0.995f * s_dc_y1;        /* fc ~ 6.6 Hz */
    s_dc_x1 = x;
    s_dc_y1 = y;

    /* Eco y reverb corren siempre para tener sus lineas de retardo al dia; el modo solo
     * elige que salida se usa. El reverb recibe la salida del eco si el eco esta activo. */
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

/* Un bloque del ADC: FIR de 2 etapas (siempre se calcula) y salida segun el modo */
static void process_block(const uint16_t *blk)
{
    uint32_t n = firf_process_block(blk, AUDIO_ADC_BLOCK, s_fir_out, s_pick_out);

    uint32_t mode = s_mode;

    for (uint32_t j = 0u; j < n; j++)
    {
        output_sample((mode == MODE_NOFIR) ? s_pick_out[j] : s_fir_out[j], mode);
    }
}

/* Procesa un bloque y mide cuantos ciclos tarda */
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

/* Naranja = modo 0. Verde: en los modos 1..4 parpadea (apagon corto) tantas veces como el modo. */
static void show_mode(void)
{
    uint32_t mode = s_mode;
    g_mode = mode;

    if (mode == MODE_NOFIR) { gpio_setPin(D, LED_ORANGE); } else { gpio_clearPin(D, LED_ORANGE); }
}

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

int main(void)
{
    gpio_initPort(D);
    gpio_initPort(A);
    gpio_setPinMode(A, 0, 0);                        /* boton azul de usuario */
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

    timer_init(TIM_2);                               /* retardos del codec */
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
                gpio_setPin(D, LED_BLUE);            /* el ADC nunca entrego un bloque */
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

        /* Boton con antirrebote (~8 bloques ADC = ~20 ms) */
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

void _init(void) { }
void _fini(void) { }