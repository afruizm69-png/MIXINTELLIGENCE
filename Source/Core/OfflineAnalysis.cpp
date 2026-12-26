#include "OfflineAnalysis.h"
#include <algorithm>

namespace mi
{
OfflineResult analyseOffline (const float* left, const float* right, long long numSamples, double sampleRate,
                              float dropRangeLU, double dropWindowSec,
                              const std::function<void (float)>& progress,
                              const std::atomic<bool>* cancel)
{
    OfflineResult res;
    if (numSamples <= 0 || sampleRate <= 0) return res;

    const int block = 4096;
    auto run = [&] (Analyzer& a, float progressOffset) -> bool
    {
        for (long long pos = 0; pos < numSamples; pos += block)
        {
            if (cancel && cancel->load()) return false;
            const int len = (int) std::min<long long> (block, numSamples - pos);
            a.process (left + pos, right + pos, len);
            if (progress && (pos / block) % 64 == 0)
                progress (progressOffset + 0.5f * (float) pos / (float) numSamples);
        }
        return true;
    };

    // Pasada 1: canción completa
    Analyzer full;
    full.prepare (sampleRate);
    if (! run (full, 0.0f)) return res;
    res.full = full.makeSnapshot (false);

    // Localizar drop principal: ventana con mayor short-term medio
    const auto& st = res.full.stHistory;           // 1 valor / 100 ms, empieza a los 3 s
    const int win = std::max (1, (int) (dropWindowSec * 10.0));
    if ((int) st.size() > win)
    {
        double acc = 0; for (int i = 0; i < win; ++i) acc += dbToPower (st[(size_t) i]);
        double best = acc; int bestIdx = 0;
        for (int i = win; i < (int) st.size(); ++i)
        {
            acc += dbToPower (st[(size_t) i]) - dbToPower (st[(size_t) (i - win)]);
            if (acc > best) { best = acc; bestIdx = i - win + 1; }
        }
        // st[i] cubre la ventana que termina en (i + 30) * 0.1 s
        res.dropStartSec = std::max (0.0, (bestIdx + 30) * 0.1 - 3.0);
        res.dropEndSec   = std::min ((double) numSamples / sampleRate, res.dropStartSec + dropWindowSec);
    }
    else
    {
        res.dropStartSec = 0.0;
        res.dropEndSec = (double) numSamples / sampleRate;
    }

    // Pasada 2: solo drops (umbral fijo = máximo short-term − rango)
    Analyzer drops;
    drops.prepare (sampleRate);
    AnalyzerConfig cfg;
    cfg.focus = FocusMode::Drops;
    cfg.dropRangeLU = dropRangeLU;
    cfg.fixedDropThreshold = res.full.loud.maxShortTerm - dropRangeLU;
    drops.setConfig (cfg);
    if (! run (drops, 0.5f)) return res;
    res.drops = drops.makeSnapshot (false);

    if (progress) progress (1.0f);
    res.ok = res.full.valid;
    return res;
}
} // namespace mi
