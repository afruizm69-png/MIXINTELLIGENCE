#pragma once
// Comparación mezcla vs referencia con compensación de sonoridad.
// Todas las diferencias espectrales se calculan con ambos espectros
// normalizados a su sonoridad (K-weighted), de modo que "más volumen" no se
// confunde con "más graves" o "más agudos".
#include "AnalysisTypes.h"

namespace mi
{
struct BandComparison
{
    float midDiffDb = 0;     // (mezcla − ref) normalizado, Mid
    float sideDiffDb = 0;    // idem Side
    float totalDiffDb = 0;   // idem total
    float widthDiffDb = 0;   // (S/M mezcla) − (S/M ref)
    float corrMix = 1, corrRef = 1;
    float balanceMix = 0, balanceRef = 0;
    float sideToMidMix = -60, sideToMidRef = -60;
    float widthPctMix = 0, widthPctRef = 0;
    bool  reliable = false;  // ambas señales tienen energía significativa en la banda
};

struct ComparisonResult
{
    bool valid = false;
    float loudnessOffsetDb = 0;      // sonoridad espectral mezcla − ref (lo que se compensa)
    float tonalAnchorDb = 0;         // constante restada para minimizar la corrección (mediana)
    float lufsDiff = 0;              // focus loudness mezcla − ref
    float integratedDiff = 0;
    float psrDiff = 0, plrDiff = 0, truePeakDiff = 0, crestDiff = 0, lraDiff = 0, rmsDiff = 0;
    std::array<BandComparison, kNumBands> bands {};
    BandComparison overall;
    std::vector<float> curveFreqs, curveDiffTotal, curveDiffMid, curveDiffSide;
};

/** Resultado del inspector puntual (p. ej. "¿qué pasa a 500 Hz?"). */
struct PointComparison
{
    bool  valid = false;
    float freqHz = 0, loHz = 0, hiHz = 0;
    BandMetrics mix, ref;
    float midDiffDb = 0, sideDiffDb = 0, totalDiffDb = 0;
    float widthDiffDb = 0;
    float widthControlPct = 100;     // valor del control de anchura (M/S) para igualar la referencia
    float suggestedMidGainDb = 0;    // EQ en Mid
    float suggestedSideGainDb = 0;   // EQ en Side
    bool  phaseWarning = false;
};

class ComparisonEngine
{
public:
    static ComparisonResult compare (const AnalysisSnapshot& mix, const AnalysisSnapshot& ref);

    /** Analiza una banda alrededor de una frecuencia (ancho en octavas, por defecto 1/3). */
    static PointComparison compareAt (const AnalysisSnapshot& mix, const AnalysisSnapshot& ref,
                                      float freqHz, float octaves = 1.0f / 3.0f);

    /** Factor de anchura (S' = w·S) para pasar de la relación S/M actual a la objetivo. */
    static float widthFactorFor (float sideToMidMixDb, float sideToMidRefDb)
    {
        return (float) dbToAmp (sideToMidRefDb - sideToMidMixDb);   // sqrt(r_ref / r_mix)
    }
};
} // namespace mi
