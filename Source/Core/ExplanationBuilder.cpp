#include "ExplanationBuilder.h"
#include <sstream>
#include <cstdio>

namespace mi
{
namespace
{
    const char* severityTag (Severity s)
    {
        switch (s)
        {
            case Severity::Critical:   return "[CRÍTICO]";
            case Severity::Warning:    return "[IMPORTANTE]";
            case Severity::Suggestion: return "[SUGERENCIA]";
            default:                   return "[INFO]";
        }
    }

    std::string num (double v, int d = 1)
    {
        char b[32]; std::snprintf (b, sizeof (b), "%.*f", d, v); return b;
    }
}

std::string ExplanationBuilder::buildReport (const RecommendationResult& rr, const ComparisonResult& cmp,
                                             const AnalysisSnapshot& mix, const AnalysisSnapshot& ref,
                                             const GenreProfile& profile)
{
    std::ostringstream o;
    if (! rr.valid)
    {
        o << "Reproduce tu mezcla (al menos 10–20 s del drop) y carga una referencia para obtener recomendaciones.";
        return o.str();
    }

    o << "PERFIL: " << profile.name << "\n" << rr.summary << "\n\n";

    o << "Lectura rápida:\n";
    // Las 3 bandas con más diferencia tonal
    std::array<int, kNumBands> idx {};
    for (int k = 0; k < kNumBands; ++k) idx[(size_t) k] = k;
    std::sort (idx.begin(), idx.end(), [&] (int a, int b)
    {
        return std::abs (cmp.bands[(size_t) a].midDiffDb) * profile.weight[(size_t) a]
             > std::abs (cmp.bands[(size_t) b].midDiffDb) * profile.weight[(size_t) b];
    });
    for (int i = 0; i < 3; ++i)
    {
        const int k = idx[(size_t) i];
        const auto& b = cmp.bands[(size_t) k];
        if (! b.reliable || std::abs (b.midDiffDb) < 0.5f) continue;
        o << " • " << profile.bandLabels[(size_t) k] << " (" << formatHz (bandCenter (k)) << "): "
          << (b.midDiffDb > 0 ? "sobra " : "falta ") << num (std::abs (b.midDiffDb)) << " dB en Mid";
        if (std::abs (b.widthDiffDb) > 2.0f)
            o << "; " << (b.widthDiffDb > 0 ? "más ancha" : "más estrecha") << " que la referencia (" << num (std::abs (b.widthDiffDb)) << " dB S/M)";
        o << ".\n";
    }
    o << " • Sonoridad (" << (mix.loud.focusLoudness > -70 ? num (mix.loud.focusLoudness) : std::string ("—")) << " vs "
      << num (ref.loud.focusLoudness) << " LUFS), PSR " << num (mix.loud.psr) << " vs " << num (ref.loud.psr)
      << " dB, True Peak " << num (mix.loud.truePeak, 2) << " vs " << num (ref.loud.truePeak, 2) << " dBTP.\n";
    o << " • Comparación hecha con compensación de sonoridad (offset " << num (cmp.loudnessOffsetDb) << " dB): "
         "las diferencias de EQ no dependen del volumen.\n\n";

    o << "Recomendaciones:\n";
    int n = 1;
    for (const auto& r : rr.recs)
    {
        o << n++ << ". " << severityTag (r.severity) << " " << r.title;
        if (r.applicable) o << "  (aplicable)";
        o << "\n   " << r.detail << "\n";
    }
    if (rr.recs.empty())
        o << "Tu mezcla está dentro de las tolerancias del perfil " << profile.name << ". Buen trabajo.\n";

    o << "\nFlujo recomendado: aplica, reinicia el análisis de la mezcla (se hace automáticamente), "
         "reproduce de nuevo el mismo tramo y repite hasta que la similitud deje de subir. "
         "Las correcciones del plugin son un punto de partida: lo ideal es trasladarlas a las pistas individuales.";
    return o.str();
}

std::string ExplanationBuilder::describePoint (const PointComparison& p, const GenreProfile& profile)
{
    std::ostringstream o;
    if (! p.valid)
    {
        o << "Sin energía suficiente alrededor de " << formatHz (p.freqHz) << " en una de las dos señales.";
        return o.str();
    }
    o << "Banda " << formatHz (p.loHz) << "–" << formatHz (p.hiHz) << " (centro " << formatHz (p.freqHz) << ")\n";
    o << "Mid:  " << formatDb (p.midDiffDb) << " respecto a la referencia (normalizado por sonoridad)\n";
    o << "Side: " << formatDb (p.sideDiffDb) << "\n";
    o << "Side/Mid: " << num (p.mix.sideToMidDb) << " dB (mezcla) vs " << num (p.ref.sideToMidDb) << " dB (ref)\n";
    o << "Correlación: " << num (p.mix.correlation, 2) << " vs " << num (p.ref.correlation, 2) << "\n";
    o << "Balance L/R: " << num (p.mix.balanceDb) << " dB vs " << num (p.ref.balanceDb) << " dB\n";
    o << "=> Control de anchura M/S en esta banda: " << num (p.widthControlPct, 0) << " %\n";
    o << "=> EQ sugerida: Mid " << formatDb (p.suggestedMidGainDb) << ", Side " << formatDb (p.suggestedSideGainDb) << "\n";
    if (p.phaseWarning)
        o << "ATENCIÓN: correlación baja en tu mezcla. No ensanches esta zona hasta revisar la fase de sus capas.\n";
    (void) profile;
    return o.str();
}

std::string ExplanationBuilder::buildLLMPrompt (const RecommendationResult& rr, const ComparisonResult& cmp,
                                                const AnalysisSnapshot& mix, const AnalysisSnapshot& ref,
                                                const GenreProfile& profile, const std::string& userQuestion)
{
    std::ostringstream o;
    o << "Eres un ingeniero de mezcla y mastering experto en " << profile.name
      << ". Responde en español, de forma concreta y práctica (máx. 250 palabras). "
         "Explica al productor QUÉ hacer en sus pistas (no solo en el master) para acercarse a la referencia. "
         "No inventes datos: usa únicamente estas medidas.\n\n";
    o << "MEDIDAS (mezcla vs referencia, espectros normalizados por sonoridad):\n";
    o << "Sonoridad foco: " << num (mix.loud.focusLoudness) << " vs " << num (ref.loud.focusLoudness) << " LUFS\n";
    o << "PSR: " << num (mix.loud.psr) << " vs " << num (ref.loud.psr) << " dB; True Peak: "
      << num (mix.loud.truePeak, 2) << " vs " << num (ref.loud.truePeak, 2) << " dBTP\n";
    o << "Cresta low-end 40-150 Hz: " << num (mix.loud.lowEndCrest) << " vs " << num (ref.loud.lowEndCrest) << " dB\n";
    for (int k = 0; k < kNumBands; ++k)
    {
        const auto& b = cmp.bands[(size_t) k];
        o << profile.bandLabels[(size_t) k] << " " << formatHz (bandEdges()[(size_t) k].lo) << "-" << formatHz (bandEdges()[(size_t) k].hi)
          << ": Mid " << formatDb (b.midDiffDb) << ", Side " << formatDb (b.sideDiffDb)
          << ", S/M " << num (b.sideToMidMix) << "/" << num (b.sideToMidRef) << " dB"
          << ", corr " << num (b.corrMix, 2) << "/" << num (b.corrRef, 2) << "\n";
    }
    o << "\nRECOMENDACIONES DEL MOTOR DSP:\n";
    for (const auto& r : rr.recs) o << "- " << r.title << "\n";
    o << "\n" << (userQuestion.empty() ? std::string ("Explica las 3 prioridades principales y cómo abordarlas.") : userQuestion) << "\n";
    return o.str();
}
} // namespace mi
