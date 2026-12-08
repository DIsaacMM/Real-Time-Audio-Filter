/**
 * @file fir_fast.h
 * @brief Cadena FIR de 2 etapas con diezmado, por bloques y optimizada (C99, float).
 *
 * Calcula EXACTAMENTE lo mismo que fir.c (fir1 21 taps M=4 -> fir2 61 taps M=3, con los
 * coeficientes de fir_coefs.h), pero cuesta unas 5 veces menos CPU:
 *   - trabaja por bloques sobre buffers lineales (sin llamada ni indice circular por muestra)
 *   - aprovecha que los coeficientes son simetricos (fase lineal): suma primero las dos
 *     muestras que comparten coeficiente y multiplica una sola vez (la mitad de las MAC)
 *   - usa dos acumuladores para que la FPU no espere el resultado anterior
 *
 * Restricciones: n debe ser multiplo de FIR1_M*FIR2_M (12) y <= FIRF_BLOCK_MAX.
 */

#ifndef FIR_FAST_H
#define FIR_FAST_H

#include <stdint.h>

#define FIRF_BLOCK_MAX   480u      /**< muestras de ADC maximas por llamada */

/** Limpia los historiales de las dos etapas. */
void firf_init(void);

/**
 * @brief Procesa n muestras crudas del ADC (0..4095).
 * @param adc   entradas a 100 kHz
 * @param n     cantidad (multiplo de 12, <= FIRF_BLOCK_MAX)
 * @param out   salida filtrada a 8333 Hz en -1..1 (n/12 muestras)
 * @param pick  si no es NULL, recibe ademas la muestra cruda (-1..1) en el instante de cada
 *              salida (diezmado sin filtrar, para comparar). n/12 muestras.
 * @return numero de muestras escritas en out
 */
uint32_t firf_process_block(const uint16_t *adc, uint32_t n, float *out, float *pick);

#endif /* FIR_FAST_H */
