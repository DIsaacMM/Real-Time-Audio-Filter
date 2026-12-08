/**
 * @file audio_chain.c
 * @brief Cadena DSP: ADC -> FIR (2 etapas) -> bloqueo DC -> echo -> reverb -> FIFO.
 *
 * Las funciones se compilan con -O2 aunque el makefile use -O0: a 16 MHz el lazo del
 * FIR no alcanza sin optimizar.
 */
#pragma GCC optimize ("O2")

#include "audio_chain.h"
#include "fir.h"
#include "fir_coefs.h"
#include "echo.h"
#include "reverb.h"

#define FIFO_SIZE   256u                 /* potencia de 2 */
#define FIFO_MASK   (FIFO_SIZE - 1u)

typedef struct
{
    volatile uint16_t head;              /* escribe el productor */
    volatile uint16_t tail;              /* escribe el consumidor */
    volatile int16_t  buf[FIFO_SIZE];
} fifo_t;

static echo_t        s_echo;
static reverb_t      s_reverb;

static fifo_t        s_fifo_i2s;

static volatile audio_mode_t s_mode = AUDIO_MODE_ECHO_REVERB;
static volatile float        s_gain = AUDIO_DEFAULT_GAIN;
static volatile uint8_t      s_primed = 0u;

static float s_dc_x1 = 0.0f;
static float s_dc_y1 = 0.0f;

static volatile uint32_t s_overruns   = 0u;
static volatile uint32_t s_underruns  = 0u;

static uint8_t fifo_push(fifo_t *f, int16_t v)
{
    uint16_t next = (uint16_t)((f->head + 1u) & FIFO_MASK);

    if (next == f->tail)
    {
        return 0u;                       /* llena */
    }
    f->buf[f->head] = v;
    __asm volatile ("" ::: "memory");    /* el dato debe quedar escrito antes de mover head */
    f->head = next;
    return 1u;
}

static uint8_t fifo_pop(fifo_t *f, int16_t *v)
{
    if (f->tail == f->head)
    {
        return 0u;                       /* vacia */
    }
    *v = f->buf[f->tail];
    __asm volatile ("" ::: "memory");
    f->tail = (uint16_t)((f->tail + 1u) & FIFO_MASK);
    return 1u;
}

static uint32_t fifo_level(const fifo_t *f)
{
    return (uint32_t)((f->head - f->tail) & FIFO_MASK);
}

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

void audio_chain_set_mode(audio_mode_t m)   { s_mode = m; }
audio_mode_t audio_chain_get_mode(void)     { return s_mode; }
void audio_chain_set_gain(float gain)       { s_gain = gain; }
float audio_chain_get_gain(void)            { return s_gain; }

/* Ganancia de compensacion por modo: eco y reverb traen un out_gain que baja su nivel
 * (eco ~0.55, reverb 0.35), asi que sin esto cada modo suena a distinto volumen. */
#define MAKEUP_BYPASS       1.0f
#define MAKEUP_ECHO         1.8f
#define MAKEUP_REVERB       2.0f
#define MAKEUP_ECHO_REVERB  3.0f

/* Limitador suave: lineal hasta LIM_KNEE y despues comprime hacia 1.0 sin recorte duro
 * (sin libm: usa t/(1+t) en vez de tanh). Pendiente continua en la rodilla. */
#define LIM_KNEE            0.6f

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

/* Una muestra a FIR_FS_OUT_HZ (ya filtrada): DC -> efectos -> FIFO. */
static void process_output_sample(float x)
{
    /* Bloqueo de DC: y[n] = x[n] - x[n-1] + 0.995*y[n-1]  (fc ~ 6.6 Hz a 8.3 kHz) */
    float y = x - s_dc_x1 + 0.995f * s_dc_y1;
    s_dc_x1 = x;
    s_dc_y1 = y;

    /* Los dos efectos corren siempre para que sus lineas de retardo esten al dia
     * al cambiar de modo; el modo solo elige que salida se usa. */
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

/* n debe ser multiplo de 12 (FIR1_M * FIR2_M); AUDIO_ADC_BLOCK ya lo es. Si llegara mas de
 * FIRF_BLOCK_MAX se procesa en trozos. Lo que sobre de un multiplo de 12 se descarta. */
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

uint32_t audio_chain_overruns(void)   { return s_overruns; }
uint32_t audio_chain_underruns(void)  { return s_underruns; }
uint32_t audio_chain_fifo_level(void) { return fifo_level(&s_fifo_i2s); }