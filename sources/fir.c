/**
 * @file fir_fast.c
 * @brief FIR de 2 etapas por bloques, con simetria. Ver fir_fast.h.
 */

#pragma GCC optimize ("O2,unroll-loops")   /* a 16 MHz el FIR necesita optimizacion; desenrollar quita los saltos */

#include "fir.h"
#include "fir_coefs.h"

#define M12            (FIR1_M * FIR2_M)
#define HIST1          (FIR1_TAPS - 1u)
#define HIST2          (FIR2_TAPS - 1u)
#define N2_MAX         (FIRF_BLOCK_MAX / FIR1_M)

/* Los dos filtros son de fase lineal: h[k] == h[N-1-k]. Si alguien regenera fir_coefs.h con
 * otro diseno no simetrico, esto deja de ser valido. */
typedef char firf_check_taps_odd1[(FIR1_TAPS & 1u) ? 1 : -1];
typedef char firf_check_taps_odd2[(FIR2_TAPS & 1u) ? 1 : -1];
typedef char firf_check_block[((FIRF_BLOCK_MAX % M12) == 0u) ? 1 : -1];

/* x1: ultimas HIST1 muestras del bloque anterior + el bloque nuevo (ya sin el 2048 del ADC)
 * x2: ultimas HIST2 salidas de la etapa 1 + las nuevas */
static float s_x1[HIST1 + FIRF_BLOCK_MAX];
static float s_x2[HIST2 + N2_MAX];

void firf_init(void)
{
    for (uint32_t i = 0u; i < (HIST1 + FIRF_BLOCK_MAX); i++) { s_x1[i] = 0.0f; }
    for (uint32_t i = 0u; i < (HIST2 + N2_MAX); i++)         { s_x2[i] = 0.0f; }
}

/* y = sum_{k=0}^{N-1} h[k] * w[N-1-k] con h simetrica.
 * w apunta a la muestra MAS VIEJA de la ventana (w[N-1] es la mas nueva). */
static inline __attribute__((always_inline))
float sym_fir(const float *w, const float *h, uint32_t half)
{
    const uint32_t last = 2u * half;               /* N-1 */
    float a0 = h[half] * w[half];                  /* tap central */
    float a1 = 0.0f;
    uint32_t k = 0u;

    for (; (k + 1u) < half; k += 2u)
    {
        a0 += h[k]      * (w[k]      + w[last - k]);
        a1 += h[k + 1u] * (w[k + 1u] + w[last - k - 1u]);
    }
    if (k < half)
    {
        a0 += h[k] * (w[k] + w[last - k]);
    }
    return a0 + a1;
}

uint32_t firf_process_block(const uint16_t *adc, uint32_t n, float *out, float *pick)
{
    if ((n == 0u) || (n > FIRF_BLOCK_MAX) || ((n % M12) != 0u))
    {
        return 0u;
    }

    const uint32_t n1 = n / FIR1_M;                /* salidas de la etapa 1 */
    const uint32_t n2 = n / M12;                   /* salidas de la etapa 2 */

    /* Entrada a float (sin escalar: el 1/2048 se aplica al final, una vez por salida) */
    float *x1 = &s_x1[HIST1];
    for (uint32_t i = 0u; i < n; i++)
    {
        x1[i] = (float)((int32_t)adc[i] - 2048);
    }

    /* Etapa 1: la salida j usa la ventana que termina en la muestra 4j+3 del bloque */
    float *x2 = &s_x2[HIST2];
    for (uint32_t j = 0u; j < n1; j++)
    {
        x2[j] = sym_fir(&s_x1[FIR1_M * j + (FIR1_M - 1u)], fir1_coef, (FIR1_TAPS - 1u) / 2u);
    }

    /* Etapa 2: la salida j usa la ventana que termina en la salida 3j+2 de la etapa 1 */
    const float scale = 1.0f / 2048.0f;
    for (uint32_t j = 0u; j < n2; j++)
    {
        out[j] = scale * sym_fir(&s_x2[FIR2_M * j + (FIR2_M - 1u)], fir2_coef, (FIR2_TAPS - 1u) / 2u);
    }

    if (pick != 0)
    {
        for (uint32_t j = 0u; j < n2; j++)
        {
            pick[j] = scale * x1[M12 * j + (M12 - 1u)];
        }
    }

    /* Historial para el bloque siguiente: las ultimas HIST muestras */
    for (uint32_t i = 0u; i < HIST1; i++) { s_x1[i] = s_x1[n + i]; }
    for (uint32_t i = 0u; i < HIST2; i++) { s_x2[i] = s_x2[n1 + i]; }

    return n2;
}
