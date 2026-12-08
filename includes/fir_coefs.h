/**
 * @file fir_coefs.h
 * @brief Coeficientes y parámetros de diseño para el filtro FIR antisolapamiento de 2 etapas.
 * @details Archivo autogenerado mediante `fir_design.py`. Define las frecuencias de muestreo
 *          de entrada/salida, el orden y factor de diezmado de cada etapa, así como los arreglos
 *          de coeficientes en punto flotante de precisión simple.
 * @warning **NO editar este archivo manualmente.** Cualquier cambio en las especificaciones del
 *          filtro debe regenerarse desde el script de diseño para preservar la simetría de fase lineal.
 */

#ifndef FIR_COEFS_H
#define FIR_COEFS_H

/** @name Parámetros de muestreo y arquitectura multietapa
 *  @{
 */
#define FIR_FS_IN_HZ   100000u  /**< Frecuencia de muestreo de entrada al filtro (Hz) */
#define FIR_FS_OUT_HZ  8333u    /**< Frecuencia de muestreo resultante tras diezmado (usar en echo/reverb) */
#define FIR1_TAPS      21u      /**< Número de coeficientes (taps) de la etapa 1 */
#define FIR1_M         4u       /**< Factor de diezmado de la etapa 1 (`100 kHz -> 25 kHz`) */
#define FIR2_TAPS      61u      /**< Número de coeficientes (taps) de la etapa 2 */
#define FIR2_M         3u       /**< Factor de diezmado de la etapa 2 (`25 kHz -> 8,333.33 Hz`) */
/** @} */

/**
 * @brief Coeficientes simétricos de fase lineal (Tipo I) de la etapa 1 (`21 taps`, `M = 4`).
 */
static const float fir1_coef[21] =
{
    6.493165253e-04f, 1.633088969e-03f, -1.339758399e-18f, -7.655459510e-03f,
    -1.929845565e-02f, -2.279445359e-02f, 6.369652956e-18f, 5.931829822e-02f,
    1.435920919e-01f, 2.194888671e-01f, 2.501334120e-01f, 2.194888671e-01f,
    1.435920919e-01f, 5.931829822e-02f, 6.369652956e-18f, -2.279445359e-02f,
    -1.929845565e-02f, -7.655459510e-03f, -1.339758399e-18f, 1.633088969e-03f,
    6.493165253e-04f,
};

/**
 * @brief Coeficientes simétricos de fase lineal (Tipo I) de la etapa 2 (`61 taps`, `M = 3`).
 */
static const float fir2_coef[61] =
{
    1.272551139e-18f, -3.094996167e-04f, -4.672890272e-04f, -4.620561364e-18f,
    9.135921280e-04f, 1.215184185e-03f, -1.785954103e-18f, -2.012146084e-03f,
    -2.524254752e-03f, -9.725302424e-18f, 3.824018188e-03f, 4.634444431e-03f,
    1.812324213e-17f, -6.646165934e-03f, -7.882962826e-03f, -3.158878896e-17f,
    1.093811572e-02f, 1.282396407e-02f, -8.491014379e-18f, -1.756807603e-02f,
    -2.058901787e-02f, -3.939009441e-17f, 2.864116423e-02f, 3.420370863e-02f,
    -1.172074410e-17f, -5.133799270e-02f, -6.585563565e-02f, 1.266841146e-17f,
    1.363126632e-01f, 2.749670243e-01f, 3.334383228e-01f, 2.749670243e-01f,
    1.363126632e-01f, 1.266841146e-17f, -6.585563565e-02f, -5.133799270e-02f,
    -1.172074410e-17f, 3.420370863e-02f, 2.864116423e-02f, -3.939009441e-17f,
    -2.058901787e-02f, -1.756807603e-02f, -8.491014379e-18f, 1.282396407e-02f,
    1.093811572e-02f, -3.158878896e-17f, -7.882962826e-03f, -6.646165934e-03f,
    1.812324213e-17f, 4.634444431e-03f, 3.824018188e-03f, -9.725302424e-18f,
    -2.524254752e-03f, -2.012146084e-03f, -1.785954103e-18f, 1.215184185e-03f,
    9.135921280e-04f, -4.620561364e-18f, -4.672890272e-04f, -3.094996167e-04f,
    1.272551139e-18f,
};

#endif /* FIR_COEFS_H */