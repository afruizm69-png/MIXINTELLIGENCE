#include "ComparisonEngine.h"
#include <algorithm>

namespace mi
{
namespace
{
    BandComparison compareBands (const BandMetrics& m, const BandMetrics& r, double mixNorm, double refNorm)
    {
        BandComparison c;
        c.midDiffDb   = (float) ((m.midDb   - mixNorm) - (r.midDb   - refNorm));
        c.sideDiffDb  = (float) ((m.sideDb  - mixNorm) - (r.sideDb  - refNorm));
        c.totalDiffDb = (float) ((m.totalDb - mixNorm) - (r.totalDb - refNorm));
        c.widthDiffDb = m.sideToMidDb - r.sideToMidDb;
        c.corrMix = m.correlation;     c.corrRef = r.correlation;
        c.balanceMix = m.balanceDb;    c.balanceRef = r.balanceDb;
        c.sideToMidMix = m.sideToMidDb; c.sideToMidRef = r.sideToMidDb;
        c.widthPctMix = m.widthPct;    c.widthPctRef = r.widthPct;
        // Banda fiable si ambas están a menos de 50 dB de su sonoridad global
        c.reliable = (m.totalDb - mixNorm) > -50.0 && (r.totalDb - refNorm) > -50.0;
        // Las diferencias de Side solo tienen sentido si hay Side real (> -40 dB del Mid)
        auto clampDiff = [] (float d) { return std::clamp (d, -24.0f, 24.0f); };
        c.midDiffDb = clampDiff (c.midDiffDb);
        c.sideDiffDb = clampDiff (c.sideDiffDb);
        c.totalDiffDb = clampDiff (c.totalDiffDb);
        return c;
    }
}

ComparisonResult ComparisonEngine::compare (const AnalysisSnapshot& mix, const AnalysisSnapshot& ref)
{
    ComparisonResult res;
    if (! mix.valid || ! ref.valid) return res;
    res.valid = true;

    double mn = mix.spectralLoudness;
    const double rn = ref.spectralLoudness;
    res.loudnessOffsetDb = (float) (mn - rn);

    const auto& lm = mix.loud; const auto& lr = ref.loud;
    res.lufsDiff       = lm.focusLoudness - lr.focusLoudness;
    res.integratedDiff = lm.integrated - lr.integrated;
    res.psrDiff        = lm.psr - lr.psr;
    res.plrDiff        = lm.plr - lr.plr;
    res.truePeakDiff   = lm.truePeak - lr.truePeak;
    res.crestDiff      = lm.lowEndCrest - lr.lowEndCrest;
    res.lraDiff        = lm.lra - lr.lra;
    res.rmsDiff        = lm.rms - lr.rms;

    for (int k = 0; k < kNumBands; ++k)
        res.bands[(size_t) k] = compareBands (mix.bands[(size_t) k], ref.bands[(size_t) k], mn, rn);

    // Anclaje tonal: la normalización por sonoridad deja libre una constante (una ganancia).
    // La fijamos en la mediana de las diferencias de las bandas fiables, de modo que la
    // corrección propuesta sea la mínima (pocos filtros grandes en vez de mover todo).
    {
        std::vector<float> d;
        for (int k = 1; k < kNumBands - 1; ++k)
            if (res.bands[(size_t) k].reliable) d.push_back (res.bands[(size_t) k].totalDiffDb);
        if (d.size() >= 3)
        {
            std::nth_element (d.begin(), d.begin() + (long) d.size() / 2, d.end());
            res.tonalAnchorDb = d[d.size() / 2];
        }
        for (auto& b : res.bands)
        {
            b.midDiffDb -= res.tonalAnchorDb; b.sideDiffDb -= res.tonalAnchorDb; b.totalDiffDb -= res.tonalAnchorDb;
        }
        mn += res.tonalAnchorDb;   // aplicado también a curvas y al resultado global
    }
    res.overall = compareBands (mix.overall, ref.overall, mn, rn);

    if (mix.curveTotalDb.size() == ref.curveTotalDb.size() && ! mix.curveTotalDb.empty())
    {
        const size_t n = mix.curveTotalDb.size();
        res.curveFreqs = mix.curveFreqs;
        res.curveDiffTotal.resize (n); res.curveDiffMid.resize (n); res.curveDiffSide.resize (n);
        for (size_t i = 0; i < n; ++i)
        {
            res.curveDiffTotal[i] = std::clamp ((float) ((mix.curveTotalDb[i] - mn) - (ref.curveTotalDb[i] - rn)), -24.0f, 24.0f);
            res.curveDiffMid[i]   = std::clamp ((float) ((mix.curveMidDb[i]   - mn) - (ref.curveMidDb[i]   - rn)), -24.0f, 24.0f);
            res.curveDiffSide[i]  = std::clamp ((float) ((mix.curveSideDb[i]  - mn) - (ref.curveSideDb[i]  - rn)), -24.0f, 24.0f);
        }
    }
    return res;
}

PointComparison ComparisonEngine::compareAt (const AnalysisSnapshot& mix, const AnalysisSnapshot& ref,
                                             float freqHz, float octaves)
{
    PointComparison p;
    if (! mix.valid || ! ref.valid || ! mix.spectrum || ! ref.spectrum) return p;

    const double half = std::pow (2.0, octaves * 0.5);
    p.freqHz = freqHz;
    p.loHz = (float) (freqHz / half);
    p.hiHz = (float) (freqHz * half);
    p.mix = mix.measure (p.loHz, p.hiHz);
    p.ref = ref.measure (p.loHz, p.hiHz);

    const float anchor = compare (mix, ref).tonalAnchorDb;
    const auto c = compareBands (p.mix, p.ref, mix.spectralLoudness + anchor, ref.spectralLoudness);
    p.midDiffDb = c.midDiffDb;
    p.sideDiffDb = c.sideDiffDb;
    p.totalDiffDb = c.totalDiffDb;
    p.widthDiffDb = c.widthDiffDb;

    // Control de anchura M/S equivalente: S' = w·S con w = sqrt(r_ref / r_mix)
    float w = widthFactorFor (p.mix.sideToMidDb, p.ref.sideToMidDb);
    p.phaseWarning = p.mix.correlation < 0.2f && p.ref.correlation > 0.5f;
    if (p.phaseWarning) w = std::min (w, 1.0f);   // nunca ensanchar algo que ya tiene problemas de fase
    p.widthControlPct = std::clamp (w * 100.0f, 0.0f, 300.0f);

    p.suggestedMidGainDb = std::clamp (-p.midDiffDb, -12.0f, 12.0f);
    p.suggestedSideGainDb = std::clamp (-p.sideDiffDb, -12.0f, 12.0f);
    p.valid = c.reliable;
    return p;
}
} // namespace mi
