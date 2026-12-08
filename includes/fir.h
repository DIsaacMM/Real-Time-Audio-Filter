/**
 * @file fir.h
 * @brief Cadena de filtros FIR de 2 etapas con diezmado por bloques optimizada (C99, float).
 * @details Calcula la respuesta exacta de la cascada definida en `fir_coefs.h` (Etapa 1: 21 taps,
 *          `M=4`; Etapa 2: 61 taps, `M=3`), reduciendo ~5 veces el costo de CPU respecto a una
 *          implementación muestra a muestra mediante:
 *          - Procesamiento por bloques sobre arreglos lineales contiguos (sin aritmética circular).
 *          - Explotación de simetría de fase lineal (\f$ h[k] = h[N-1-k] \f$), sumando muestras
 *            simétricas antes de multiplicar (reducción del 50% en operaciones MAC).
 *          - Uso de doble acumulador independiente para aprovechar el pipeline de la FPU Cortex-M4.
 *
 * @warning El tamaño de bloque `n` debe ser múltiplo exacto de `FIR1_M * FIR2_M` (`12`) y no
 *          exceder @ref FIRF_BLOCK_MAX.
 */

#ifndef FIR_FAST_H
#define FIR_FAST_H

#include <stdint.h>

/** @def FIRF_BLOCK_MAX
 *  @brief Número máximo de muestras de entrada del ADC permitidas por llamada a `firf_process_block()`. */
#define FIRF_BLOCK_MAX   480u

/**
 * @brief Reinicia a cero los buffers de historial entre bloques de ambas etapas FIR.
 */
void firf_init(void);

/**
 * @brief Filtra y diezma por 12 un bloque de muestras crudas del ADC de 12 bits.
 * @param[in]  adc  Arreglo de muestras de entrada del ADC (`0..4095`) a `100 kHz`.
 * @param[in]  n    Cantidad de muestras en `adc` (debe ser múltiplo de `12` y `<= FIRF_BLOCK_MAX`).
 * @param[out] out  Buffer de salida con `n / 12` muestras filtradas a `8,333.33 Hz` en `[-1.0, 1.0]`.
 * @param[out] pick Buffer opcional (puede ser `NULL`); si se proporciona, recibe `n / 12` muestras
 *                  diezmadas sin filtrar en `[-1.0, 1.0]` para comparación directa contra `out`.
 * @return Número de muestras válidas escritas en `out` (`n / 12`), o `0` si `n` es inválido.
 */
uint32_t firf_process_block(const uint16_t *adc, uint32_t n, float *out, float *pick);

#endif /* FIR_FAST_H */