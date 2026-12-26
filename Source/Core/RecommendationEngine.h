#pragma once
// Motor de recomendaciones: convierte las diferencias medidas en ajustes
// concretos, cuantificados y aplicables por el procesador de corrección.
// Funciona 100 % en local y es determinista.
#include <vector>
#include <string>
#include "ComparisonEngine.h"
#include "GenreProfiles.h"

namespace mi
{
/** Ajustes que el procesador de corrección es capaz de aplicar. */
struct CorrectionSettings
{
    std::array<float, kNumBands> midGainDb {};    // EQ en Mid por banda
    std::array<float, kNumBands> sideGainDb {};   // EQ en Side por banda (=> anchura por banda)
    bool  bassMonoOn = false;
    float bassMonoHz = 120.0f;
    float balanceDb = 0.0f;                        // + => hacia la derecha
    float outputGainDb = 0.0f;

    float widthPct (int band) const { return (float) (100.0 * dbToAmp (sideGainDb[(size_t) band] - midGainDb[(size_t) band])); }
};

enum class RecType
{
    MidEq,        // EQ en Mid de una banda
    SideEq,       // EQ en Side / anchura de una banda
    BassMono,     // mono por debajo de X Hz
    Phase,        // problema de fase (correlación)
    Balance,      // desplazamiento L/R global
    BalanceBand,  // desplazamiento L/R de una banda (consejo)
    Loudness,     // sonoridad
    Dynamics,     // PSR / compresión / clipping
    TruePeak,     // techo de true peak
    Punch,        // cresta del low-end (kick)
    Info
};

enum class Severity { Info = 0, Suggestion = 1, Warning = 2, Critical = 3 };

struct Recommendation
{
    int id = 0;
    RecType type = RecType::Info;
    Severity severity = Severity::Suggestion;
    int band = -1;
    float freqHz = 0;
    float valueDb = 0;           // ganancia a añadir (EQ / balance) o diferencia medida
    float widthPct = 100;        // para SideEq: anchura resultante de la banda (relativa)
    float targetHz = 0;          // para BassMono
    float confidence = 1;        // 0..1
    bool  applicable = false;    // ¿lo puede aplicar el procesador?
    std::string title;           // corto, para la lista
    std::string detail;          // explicación técnica + consejo de producción
};

struct RecommendationOptions
{
    float strength = 0.8f;       // fracción de la diferencia a corregir (evita sobrecorregir)
    float maxStepDb = 6.0f;      // máximo cambio por aplicación
    float maxTotalDb = 12.0f;    // máximo acumulado por banda
};

struct RecommendationResult
{
    bool valid = false;
    float matchScore = 0;                // 0..100 (similitud con la referencia)
    float tonalScore = 0, stereoScore = 0, dynamicsScore = 0;
    std::vector<Recommendation> recs;    // ordenadas por severidad e impacto
    CorrectionSettings proposed;         // ajustes actuales + todas las recomendaciones aplicables
    std::string summary;
};

class RecommendationEngine
{
public:
    static RecommendationResult analyse (const ComparisonResult& cmp,
                                         const AnalysisSnapshot& mix,
                                         const AnalysisSnapshot& ref,
                                         const GenreProfile& profile,
                                         const CorrectionSettings& current,
                                         const RecommendationOptions& opt = {});

    /** Aplica una recomendación concreta sobre unos ajustes. */
    static void apply (const Recommendation& r, CorrectionSettings& s, const RecommendationOptions& opt = {});
};

std::string formatDb (float v, int decimals = 1);
std::string formatHz (float hz);
} // namespace mi
