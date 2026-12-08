/**
 * @file fir.c
 * @brief Filtro FIR de 2 etapas por bloques con diezmado y explotación de simetría de fase lineal.
 * @details Implementa la interfaz declarada en `fir.h` (`fir_fast`). Reduce la frecuencia de
 *          muestreo en dos etapas cascada (`FIR1_M` y `FIR2_M`, factor total `M12 = 12`)
 *          aprovechando la simetría par \f$ h[k] = h[N - 1 - k] \f$ para sumar muestras
 *          equidistantes antes de multiplicar por el coeficiente, reduciendo ~50% los productos.
 *
 * @note Se compila con `-O2,unroll-loops` para eliminar sobrecarga de saltos a 16 MHz.
 */

#pragma GCC optimize ("O2,unroll-loops")   /* a 16 MHz el FIR necesita optimizacion; desenrollar quita los saltos */

#include "fir.h"
#include "fir_coefs.h"

/** @def M12
 *  @brief Factor de diezmado total combinado de las dos etapas (`FIR1_M * FIR2_M`). */
#define M12            (FIR1_M * FIR2_M)

/** @def HIST1
 *  @brief Longitud del historial requerido entre bloques para la etapa 1 (`FIR1_TAPS - 1`). */
#define HIST1          (FIR1_TAPS - 1u)

/** @def HIST2
 *  @brief Longitud del historial requerido entre bloques para la etapa 2 (`FIR2_TAPS - 1`). */
#define HIST2          (FIR2_TAPS - 1u)

/** @def N2_MAX
 *  @brief Número máximo de muestras intermedias producidas por la etapa 1 por bloque. */
#define N2_MAX         (FIRF_BLOCK_MAX / FIR1_M)

/** @name Aserciones estáticas en tiempo de compilación
 *  @brief Verifican que el número de taps de ambas etapas sea impar (fase lineal Tipo I)
 *         y que el tamaño máximo de bloque sea múltiplo exacto del factor de diezmado total.
 *  @{
 */
typedef char firf_check_taps_odd1[(FIR1_TAPS & 1u) ? 1 : -1];
typedef char firf_check_taps_odd2[(FIR2_TAPS & 1u) ? 1 : -1];
typedef char firf_check_block[((FIRF_BLOCK_MAX % M12) == 0u) ? 1 : -1];
/** @} */

/** @brief Línea de retardo e historial de entrada de la etapa 1 (muestras ADC centradas en 0). */
static float s_x1[HIST1 + FIRF_BLOCK_MAX];

/** @brief Línea de retardo e historial de salida intermedia de la etapa 1 hacia la etapa 2. */
static float s_x2[HIST2 + N2_MAX];

/**
 * @brief Inicializa en cero los buffers de historial de ambas etapas del filtro FIR.
 */
void firf_init(void)
{
    for (uint32_t i = 0u; i < (HIST1 + FIRF_BLOCK_MAX); i++) { s_x1[i] = 0.0f; }
    for (uint32_t i = 0u; i < (HIST2 + N2_MAX); i++)         { s_x2[i] = 0.0f; }
}

/**
 * @brief Calcula la convolución puntual de un filtro FIR simétrico de longitud impar.
 * @details Evalúa \f$ y = h[\text{half}] \cdot w[\text{half}] + \sum_{k=0}^{\text{half}-1} h[k](w[k] + w[N-1-k]) \f$
 *          utilizando dos acumuladores independientes (`a0`, `a1`) para aprovechar la segmentación
 *          (pipelining) de la FPU del Cortex-M4.
 *
 * @param[in] w    Puntero a la muestra más antigua de la ventana (`w[0]` es la más vieja, `w[N-1]` la más reciente).
 * @param[in] h    Puntero al arreglo de coeficientes simétricos del filtro.
 * @param[in] half Índice del coeficiente central (`(N - 1) / 2`).
 * @return Resultado escalar de la suma de productos.
 */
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

/**
 * @brief Filtra y diezma un bloque de muestras crudas del ADC en dos etapas cascada.
 * @details Convierte las muestras de 12 bits a punto flotante centrado en cero, ejecuta la etapa 1
 *          con diezmado por `FIR1_M`, ejecuta la etapa 2 con diezmado por `FIR2_M`, escala la
 *          salida final por `1/2048` al rango normalizado `[-1.0, 1.0]` y desplaza los historiales
 *          para el siguiente bloque. Opcionalmente extrae muestras diezmadas sin filtrar (`pick`).
 *
 * @param[in]  adc  Puntero al bloque de entrada de muestras ADC de 12 bits.
 * @param[in]  n    Cantidad de muestras en `adc` (debe ser `> 0`, `<= FIRF_BLOCK_MAX` y múltiplo de `M12`).
 * @param[out] out  Buffer de salida para las `n / M12` muestras filtradas y normalizadas.
 * @param[out] pick Buffer opcional (puede ser `NULL`/`0`) para muestras diezmadas crudas sin filtrado FIR.
 * @return Número de muestras escritas en `out` (`n / M12`), o `0u` si los parámetros son inválidos.
 */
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

    /* Historial para el bloque siguiente: las últimas HIST muestras */
    for (uint32_t i = 0u; i < HIST1; i++) { s_x1[i] = s_x1[n + i]; }
    for (uint32_t i = 0u; i < HIST2; i++) { s_x2[i] = s_x2[n1 + i]; }

    return n2;
}