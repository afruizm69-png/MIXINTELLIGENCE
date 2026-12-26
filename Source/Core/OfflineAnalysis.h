#pragma once
// Análisis offline de una referencia completa: genera snapshot de canción completa
// y snapshot "solo drops", y localiza el drop principal (para el bucle de escucha).
#include <functional>
#include <atomic>
#include "Analyzer.h"

namespace mi
{
struct OfflineResult
{
    AnalysisSnapshot full, drops;
    double dropStartSec = 0, dropEndSec = 0;   // drop principal (ventana más fuerte)
    bool ok = false;
};

/** progress (0..1) y cancel opcionales. Ejecutar siempre en un hilo de fondo. */
OfflineResult analyseOffline (const float* left, const float* right, long long numSamples, double sampleRate,
                              float dropRangeLU = 4.0f, double dropWindowSec = 16.0,
                              const std::function<void (float)>& progress = {},
                              const std::atomic<bool>* cancel = nullptr);
} // namespace mi
