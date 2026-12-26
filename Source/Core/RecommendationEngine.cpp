#include "RecommendationEngine.h"
#include <algorithm>
#include <cstdio>
#include <sstream>

namespace mi
{
std::string formatDb (float v, int decimals)
{
    char buf[32];
    std::snprintf (buf, sizeof (buf), "%+.*f dB", decimals, (double) v);
    return buf;
}

std::string formatHz (float hz)
{
    char buf[32];
    if (hz >= 1000.0f) std::snprintf (buf, sizeof (buf), "%.1f kHz", (double) hz / 1000.0);
    else               std::snprintf (buf, sizeof (buf), "%.0f Hz", (double) hz);
    return buf;
}

namespace
{
    std::string fmt (const char* f, double a = 0, double b = 0, double c = 0)
    {
        char buf[512];
        std::snprintf (buf, sizeof (buf), f, a, b, c);
        return buf;
    }

    std::string bandName (const GenreProfile& p, int k)
    {
        const auto& e = bandEdges()[(size_t) k];
        return p.bandLabels[(size_t) k] + " (" + formatHz (e.lo) + "–" + formatHz (e.hi) + ")";
    }

    float clampStep (float v, const RecommendationOptions& o) { return std::clamp (v, -o.maxStepDb, o.maxStepDb); }
}

RecommendationResult RecommendationEngine::analyse (const ComparisonResult& cmp,
                                                    const AnalysisSnapshot& mix,
                                                    const AnalysisSnapshot& ref,
                                                    const GenreProfile& profile,
                                                    const CorrectionSettings& current,
                                                    const RecommendationOptions& opt)
{
    RecommendationResult res;
    if (! cmp.valid) return res;
    res.valid = true;
    res.proposed = current;
    int nextId = 1;
    auto add = [&] (Recommendation r) { r.id = nextId++; res.recs.push_back (std::move (r)); };

    // Fiabilidad estadística: con poco audio analizado bajamos la confianza.
    const float dataConf = (float) std::clamp (std::min (mix.analysedSeconds, ref.analysedSeconds) / 20.0, 0.25, 1.0);

    // ------------------------------------------------------------------ 1. Mono en graves
    // Se aprende de la referencia: ¿hasta qué frecuencia es realmente mono?
    float refMonoHz = 0.0f;
    for (int k = 0; k < kNumBands; ++k)
    {
        const auto& b = cmp.bands[(size_t) k];
        const auto& e = bandEdges()[(size_t) k];
        if (e.hi > 300.0f) break;
        if (b.sideToMidRef < -20.0f && b.corrRef > 0.9f) refMonoHz = e.hi;
        else break;
    }
    // Se aprende de la referencia, acotado por el criterio del género (evita "monoizar" medios graves útiles).
    const float monoHz = refMonoHz >= 60.0f ? std::min (refMonoHz, profile.monoBelowHz + 50.0f) : profile.monoBelowHz;

    bool needsBassMono = false;
    float worstLowCorr = 1.0f, worstLowSide = -60.0f;
    for (int k = 0; k < kNumBands; ++k)
    {
        const auto& e = bandEdges()[(size_t) k];
        if (e.hi > monoHz + 1.0f) break;
        const auto& b = cmp.bands[(size_t) k];
        if (! b.reliable) continue;
        worstLowCorr = std::min (worstLowCorr, b.corrMix);
        worstLowSide = std::max (worstLowSide, b.sideToMidMix);
        if (b.sideToMidMix > -20.0f || b.corrMix < 0.9f) needsBassMono = true;
    }
    if (needsBassMono && ! (current.bassMonoOn && current.bassMonoHz >= monoHz - 5.0f))
    {
        Recommendation r;
        r.type = RecType::BassMono;
        r.severity = worstLowCorr < 0.5f ? Severity::Critical : Severity::Warning;
        r.targetHz = std::round (monoHz / 5.0f) * 5.0f;
        r.freqHz = r.targetHz;
        r.applicable = true;
        r.confidence = dataConf;
        r.title = "Mono por debajo de " + formatHz (r.targetHz);
        r.detail = fmt ("Por debajo de %.0f Hz tu mezcla tiene Side a %.1f dB del Mid y correlación mínima de %.2f. ",
                        r.targetHz, worstLowSide, worstLowCorr)
                 + (refMonoHz >= 60.0f ? fmt ("La referencia es mono hasta %.0f Hz. ", refMonoHz)
                                       : std::string ("En ") + profile.name + " el low-end debe ser mono. ")
                 + "En club (sistemas mono o con subs centrados) el Side en graves se pierde o cancela el kick. "
                 + profile.bandHints[0];
        add (r);
    }

    // ------------------------------------------------------------------ 2. Tonalidad y anchura por banda
    double tonalErr = 0, tonalW = 0, stereoErr = 0, stereoW = 0;
    for (int k = 0; k < kNumBands; ++k)
    {
        const auto& b = cmp.bands[(size_t) k];
        if (! b.reliable) continue;
        const auto& e = bandEdges()[(size_t) k];
        const float w = profile.weight[(size_t) k];
        const bool inMonoZone = e.hi <= monoHz + 1.0f;

        tonalErr += w * std::pow (b.midDiffDb / profile.tolMidDb[(size_t) k], 2.0);
        tonalW += w;

        // --- Mid
        float gMid = 0.0f;
        if (std::abs (b.midDiffDb) > profile.tolMidDb[(size_t) k])
        {
            gMid = clampStep (-b.midDiffDb * opt.strength, opt);
            const float total = std::clamp (current.midGainDb[(size_t) k] + gMid, -opt.maxTotalDb, opt.maxTotalDb);
            gMid = total - current.midGainDb[(size_t) k];

            Recommendation r;
            r.type = RecType::MidEq;
            r.band = k;
            r.freqHz = bandCenter (k);
            r.valueDb = gMid;
            r.applicable = std::abs (gMid) > 0.05f;
            r.confidence = dataConf * std::min (1.0f, std::abs (b.midDiffDb) / (2.0f * profile.tolMidDb[(size_t) k]) + 0.5f);
            r.severity = std::abs (b.midDiffDb) > 2.5f * profile.tolMidDb[(size_t) k] ? Severity::Warning : Severity::Suggestion;
            r.title = profile.bandLabels[(size_t) k] + ": " + formatDb (gMid) + " en Mid @ " + formatHz (r.freqHz);
            r.detail = std::string ("A igual sonoridad, el Mid de ") + bandName (profile, k) + " está "
                     + formatDb (b.midDiffDb) + (b.midDiffDb > 0 ? " por encima" : " por debajo")
                     + " de la referencia (tolerancia " + profile.name + ": ±" + fmt ("%.2g", profile.tolMidDb[(size_t) k]) + " dB). "
                     + profile.bandHints[(size_t) k];
            if (r.applicable) add (r);
        }

        // --- Fase
        const bool phaseProblem = b.corrMix < 0.2f && b.corrRef > 0.5f && ! inMonoZone;
        if (phaseProblem)
        {
            Recommendation r;
            r.type = RecType::Phase;
            r.band = k;
            r.freqHz = bandCenter (k);
            r.severity = b.corrMix < 0.0f ? Severity::Critical : Severity::Warning;
            r.confidence = dataConf;
            r.applicable = false;
            r.title = "Fase en " + profile.bandLabels[(size_t) k] + fmt (": correlación %.2f (ref %.2f)", b.corrMix, b.corrRef);
            r.detail = std::string ("En ") + bandName (profile, k) + fmt (" la correlación L/R es %.2f frente a %.2f en la referencia. ", b.corrMix, b.corrRef)
                     + "Indica elementos muy descorrelados o en contrafase (chorus/unison extremos, Haas, inversión de fase en una capa). "
                     + "En mono esta zona perderá energía. Revisa las capas estéreo de esa banda antes de ensanchar nada.";
            add (r);
        }

        // --- Side / anchura (fuera de la zona mono)
        if (! inMonoZone)
        {
            stereoErr += w * std::pow (b.widthDiffDb / 3.0, 2.0);
            stereoW += w;

            const bool sideMeaningful = std::max (b.sideToMidMix, b.sideToMidRef) > -35.0f;
            if (sideMeaningful && std::abs (b.sideDiffDb) > profile.tolSideDb[(size_t) k])
            {
                float gSide = clampStep (-b.sideDiffDb * opt.strength, opt);
                if (phaseProblem) gSide = std::min (gSide, 0.0f);        // nunca ensanchar con problemas de fase
                const float total = std::clamp (current.sideGainDb[(size_t) k] + gSide, -opt.maxTotalDb, opt.maxTotalDb);
                gSide = total - current.sideGainDb[(size_t) k];

                if (std::abs (gSide) > 0.05f)
                {
                    const float newMid = current.midGainDb[(size_t) k] + gMid;
                    const float newSide = current.sideGainDb[(size_t) k] + gSide;
                    const float widthNow = (float) (100.0 * dbToAmp (newSide - newMid));
                    const float wf = ComparisonEngine::widthFactorFor (b.sideToMidMix, b.sideToMidRef);

                    Recommendation r;
                    r.type = RecType::SideEq;
                    r.band = k;
                    r.freqHz = bandCenter (k);
                    r.valueDb = gSide;
                    r.widthPct = widthNow;
                    r.applicable = true;
                    r.confidence = dataConf;
                    r.severity = std::abs (b.widthDiffDb) > 4.0f ? Severity::Warning : Severity::Suggestion;
                    r.title = profile.bandLabels[(size_t) k] + ": anchura " + fmt ("%.0f%%", widthNow) + " (Side " + formatDb (gSide) + ")";
                    r.detail = std::string ("En ") + bandName (profile, k)
                             + fmt (": relación Side/Mid %.1f dB (mezcla) vs %.1f dB (referencia); ", b.sideToMidMix, b.sideToMidRef)
                             + fmt ("anchura %.0f%% vs %.0f%%. ", b.widthPctMix, b.widthPctRef)
                             + fmt ("Para igualarla, un control de anchura M/S en esta banda debería ir a ~%.0f%%. ", std::clamp (wf * 100.0f, 0.0f, 300.0f))
                             + (b.widthDiffDb < 0 ? "Tu mezcla es más estrecha: ensancha capas (no el master) o aplica este realce de Side."
                                                  : "Tu mezcla es más ancha: reduce el Side de esta zona o el unison/estéreo de las capas.");
                    add (r);
                }
            }
        }

        // --- Balance por banda (consejo)
        const float balDiff = b.balanceMix - b.balanceRef;
        if (std::abs (balDiff) > 1.5f && b.totalDiffDb > -12.0f)
        {
            Recommendation r;
            r.type = RecType::BalanceBand;
            r.band = k;
            r.freqHz = bandCenter (k);
            r.valueDb = balDiff;
            r.severity = std::abs (balDiff) > 3.0f ? Severity::Warning : Severity::Info;
            r.confidence = dataConf;
            r.title = profile.bandLabels[(size_t) k] + ": desplazado a la " + (balDiff > 0 ? "derecha " : "izquierda ") + formatDb (std::abs (balDiff)).substr (1);
            r.detail = std::string ("El balance L/R en ") + bandName (profile, k) + fmt (" es %.1f dB (ref %.1f dB). ", b.balanceMix, b.balanceRef)
                     + "Revisa el paneo de los elementos dominantes en esa zona.";
            add (r);
        }
    }

    // ------------------------------------------------------------------ 3. Balance global
    {
        const float d = cmp.overall.balanceMix - cmp.overall.balanceRef;
        if (std::abs (d) > 0.75f)
        {
            Recommendation r;
            r.type = RecType::Balance;
            r.valueDb = std::clamp (-d, -3.0f, 3.0f);
            r.applicable = true;
            r.severity = std::abs (d) > 2.0f ? Severity::Warning : Severity::Suggestion;
            r.confidence = dataConf;
            r.title = std::string ("Balance global: corregir ") + formatDb (r.valueDb) + (r.valueDb > 0 ? " hacia la derecha" : " hacia la izquierda");
            r.detail = std::string ("La mezcla está desplazada ") + formatDb (std::abs (d)).substr (1) + " hacia la "
                     + (d > 0 ? "derecha" : "izquierda") + " respecto a la referencia.";
            add (r);
        }
    }

    // ------------------------------------------------------------------ 4. Sonoridad y dinámica
    double dynErr = 0;
    const auto& lm = mix.loud; const auto& lr = ref.loud;
    if (lm.focusLoudness > -70 && lr.focusLoudness > -70)
    {
        const float d = cmp.lufsDiff;
        dynErr += std::pow (d / 1.5, 2.0);
        if (std::abs (d) > 0.5f)
        {
            Recommendation r;
            r.type = RecType::Loudness;
            r.valueDb = -d;
            r.severity = std::abs (d) > 3.0f ? Severity::Warning : Severity::Suggestion;
            r.confidence = dataConf;
            r.title = fmt ("Sonoridad: %.1f LUFS vs %.1f LUFS (ref)", lm.focusLoudness, lr.focusLoudness);
            r.detail = d < 0 ? std::string ("Tu mezcla suena ") + formatDb (-d).substr (1) + " más baja. Sube la ganancia de entrada del clipper/limitador ~"
                               + formatDb (-d).substr (1) + " (vigila el PSR para no aplastar el kick). " + profile.dynamicsHint
                             : std::string ("Tu mezcla suena ") + formatDb (d).substr (1) + " más fuerte que la referencia. Reduce la ganancia de entrada del limitador ~"
                               + formatDb (d).substr (1) + ": ganarás transitorios.";
            add (r);
        }
        if (lm.focusLoudness < profile.lufsLow - 1.0f || lm.focusLoudness > profile.lufsHigh + 1.0f)
        {
            Recommendation r;
            r.type = RecType::Info;
            r.severity = Severity::Info;
            r.title = std::string ("Fuera del rango típico de ") + profile.name;
            r.detail = std::string ("En drops, ") + profile.name + fmt (" suele moverse entre %.1f y %.1f LUFS; ", profile.lufsLow, profile.lufsHigh)
                     + fmt ("tu mezcla está en %.1f LUFS. Es orientativo: la referencia elegida manda.", lm.focusLoudness);
            add (r);
        }
    }

    if (lm.psr > 0 && lr.psr > 0)
    {
        const float d = cmp.psrDiff;
        dynErr += std::pow (d / 1.5, 2.0);
        if (std::abs (d) > 1.0f)
        {
            Recommendation r;
            r.type = RecType::Dynamics;
            r.valueDb = d;
            r.severity = std::abs (d) > 2.5f ? Severity::Warning : Severity::Suggestion;
            r.confidence = dataConf;
            r.title = fmt ("PSR %.1f dB vs %.1f dB (ref)", lm.psr, lr.psr);
            r.detail = d > 0 ? std::string ("Tu mezcla tiene ") + formatDb (d).substr (1) + " más de relación pico/sonoridad: es más dinámica que la referencia. "
                               + "Puedes añadir ~" + formatDb (d).substr (1) + " de reducción (clipper/limitador) para acercarte a su densidad. " + profile.dynamicsHint
                             : std::string ("Tu mezcla está ") + formatDb (-d).substr (1) + " más comprimida que la referencia. "
                               + "Reduce ~" + formatDb (-d).substr (1) + " la reducción de ganancia del limitador/clipper o recupera el transitorio del kick.";
            add (r);
        }
    }

    if (lm.truePeak > profile.truePeakCeiling + 0.05f)
    {
        Recommendation r;
        r.type = RecType::TruePeak;
        r.valueDb = lm.truePeak;
        r.severity = lm.truePeak > 0.5f ? Severity::Warning : Severity::Suggestion;
        r.title = fmt ("True peak %.2f dBTP (ref %.2f)", lm.truePeak, lr.truePeak);
        r.detail = std::string ("Para ") + profile.name + fmt (" se recomienda un techo de %.1f dBTP. ", profile.truePeakCeiling)
                 + "Activa la detección true peak o el oversampling del limitador. Las plataformas de streaming convertirán y pueden generar distorsión.";
        add (r);
    }

    if (lm.lowEndCrest > 0 && lr.lowEndCrest > 0)
    {
        const float d = cmp.crestDiff;
        if (std::abs (d) > 1.5f)
        {
            Recommendation r;
            r.type = RecType::Punch;
            r.valueDb = d;
            r.severity = std::abs (d) > 3.0f ? Severity::Warning : Severity::Suggestion;
            r.confidence = dataConf;
            r.title = fmt ("Punch del low-end: cresta %.1f dB vs %.1f dB (ref)", lm.lowEndCrest, lr.lowEndCrest);
            r.detail = d < 0 ? "El kick/bajo (40–150 Hz) tiene menos transitorio que la referencia: suele deberse a clipping excesivo del kick, "
                               "sidechain demasiado largo o un limitador con ataque rápido. Prueba a clippear menos el bus del kick o a reforzar el layer de punch."
                             : "Tu low-end tiene más cresta que la referencia: la referencia está más densa/clippeada en el kick. "
                               "Un clipper suave en el bus del kick acercará la densidad sin perder pegada.";
            add (r);
        }
    }

    // ------------------------------------------------------------------ 5. Puntuación y orden
    const double tonal  = tonalW  > 0 ? std::sqrt (tonalErr / tonalW)   : 0.0;
    const double stereo = stereoW > 0 ? std::sqrt (stereoErr / stereoW) : 0.0;
    const double dyn    = std::sqrt (dynErr / 2.0);
    res.tonalScore    = (float) (100.0 * std::exp (-0.35 * tonal));
    res.stereoScore   = (float) (100.0 * std::exp (-0.35 * stereo));
    res.dynamicsScore = (float) (100.0 * std::exp (-0.35 * dyn));
    res.matchScore    = 0.5f * res.tonalScore + 0.3f * res.stereoScore + 0.2f * res.dynamicsScore;

    std::stable_sort (res.recs.begin(), res.recs.end(), [] (const Recommendation& a, const Recommendation& b)
    {
        if (a.severity != b.severity) return (int) a.severity > (int) b.severity;
        return std::abs (a.valueDb) > std::abs (b.valueDb);
    });

    for (const auto& r : res.recs)
        if (r.applicable) apply (r, res.proposed, opt);

    std::ostringstream ss;
    ss.setf (std::ios::fixed); ss.precision (0);
    ss << "Similitud " << res.matchScore << "/100 (tonal " << res.tonalScore << ", estéreo " << res.stereoScore
       << ", dinámica " << res.dynamicsScore << "). ";
    int applicableCount = 0, warnings = 0;
    for (const auto& r : res.recs) { applicableCount += r.applicable; warnings += r.severity >= Severity::Warning; }
    ss << res.recs.size() << " observaciones, " << applicableCount << " aplicables";
    if (warnings) ss << ", " << warnings << " importantes";
    ss << ".";
    res.summary = ss.str();
    return res;
}

void RecommendationEngine::apply (const Recommendation& r, CorrectionSettings& s, const RecommendationOptions& opt)
{
    if (! r.applicable) return;
    switch (r.type)
    {
        case RecType::MidEq:
            s.midGainDb[(size_t) r.band] = std::clamp (s.midGainDb[(size_t) r.band] + r.valueDb, -opt.maxTotalDb, opt.maxTotalDb);
            break;
        case RecType::SideEq:
            s.sideGainDb[(size_t) r.band] = std::clamp (s.sideGainDb[(size_t) r.band] + r.valueDb, -opt.maxTotalDb, opt.maxTotalDb);
            break;
        case RecType::BassMono:
            s.bassMonoOn = true;
            s.bassMonoHz = r.targetHz;
            for (int k = 0; k < kNumBands; ++k)        // el Side por debajo del corte ya no tiene sentido
                if (bandEdges()[(size_t) k].hi <= r.targetHz + 1.0f) s.sideGainDb[(size_t) k] = 0.0f;
            break;
        case RecType::Balance:
            s.balanceDb = std::clamp (s.balanceDb + r.valueDb, -6.0f, 6.0f);
            break;
        default: break;
    }
}
} // namespace mi
