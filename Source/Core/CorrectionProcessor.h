#pragma once
// Procesador de corrección: aplica en tiempo real las recomendaciones.
//  - EQ independiente en Mid y en Side (10 bandas cada uno)
//  - El EQ en Side por banda equivale a un control de anchura multibanda
//  - Bass mono (LR4 high-pass en Side) con frecuencia ajustable
//  - Balance L/R y ganancia de salida
// Las ganancias de cada filtro se "ajustan" (fit iterativo) para que la
// respuesta combinada coincida con el objetivo en el centro de cada banda,
// compensando el solapamiento entre filtros contiguos.
#include <array>
#include "Biquad.h"
#include "RecommendationEngine.h"

namespace mi
{
class CorrectionProcessor
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Puede llamarse desde el hilo de audio (no reserva memoria). */
    void setSettings (const CorrectionSettings& s, float amount01, bool enabled);

    void process (float* left, float* right, int numSamples) noexcept;

    /** Respuesta (dB) del EQ de Mid/Side en una frecuencia para dibujar curvas. */
    static double responseDb (const std::array<float, kNumBands>& filterGains, double f, double fs);

    /** Calcula las ganancias de filtro que producen 'targets' en los centros de banda. */
    static std::array<float, kNumBands> fitGains (const std::array<float, kNumBands>& targets, double fs);

    static BiquadCoeffs bandFilter (int band, float gainDb, double fs);

private:
    void updateCoefficients() noexcept;

    double fs = 48000.0;
    std::array<Biquad, kNumBands> midF, sideF;
    Biquad monoHp1, monoHp2;

    // objetivo (tras fit) y estado suavizado
    std::array<float, kNumBands> targetMid {}, targetSide {}, curMid {}, curSide {};
    std::array<float, kNumBands> lastReqMid {}, lastReqSide {};
    float targetMono = 0, curMono = 0;
    float bassMonoHz = 120, curMonoHz = 0;
    float targetBalance = 0, curBalance = 0;
    float targetOut = 0, curOut = 0;
    bool  enabled = true;
    float targetEnable = 1, curEnable = 1;
    bool  dirty = true;
};
} // namespace mi
