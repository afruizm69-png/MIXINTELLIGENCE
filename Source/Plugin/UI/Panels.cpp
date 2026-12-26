#include "Panels.h"

namespace mi::ui
{
namespace
{
    juce::String dbStr (float v, int dec = 1, bool sign = true)
    {
        if (v <= -100.0f) return U ("—");
        return (sign && v > 0 ? "+" : "") + juce::String (v, dec);
    }
    juce::String hzStr (float f) { return juce::String (formatHz (f)); }
}

// ============================================================================ SpectrumPanel

SpectrumPanel::SpectrumPanel (MixIntelligenceProcessor& p)
    : Panel (U ("ESPECTRO  ·  COMPENSADO EN SONORIDAD  ·  clic = inspector de banda")), proc (p)
{
    int i = 0;
    for (auto* b : { &totalBtn, &midBtn, &sideBtn })
    {
        addAndMakeVisible (*b);
        b->setClickingTogglesState (true);
        b->setRadioGroupId (101);
        b->onClick = [this, i] { mode = i; repaint(); };
        ++i;
    }
    totalBtn.setToggleState (true, juce::dontSendNotification);
}

void SpectrumPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 5).removeFromTop (20);
    for (auto* b : { &sideBtn, &midBtn, &totalBtn })
        b->setBounds (r.removeFromRight (56).reduced (2, 0));

    auto c = content().toFloat().withTrimmedTop (6);
    c.removeFromLeft (30);
    specArea = c.removeFromTop (c.getHeight() * 0.64f);
    c.removeFromTop (8);
    diffArea = c.withTrimmedBottom (14);
}

float SpectrumPanel::xToFreq (float x) const
{
    const float t = (x - specArea.getX()) / specArea.getWidth();
    return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, t));
}

float SpectrumPanel::freqToX (float f) const
{
    return specArea.getX() + specArea.getWidth() * std::log10 (juce::jmax (20.0f, f) / 20.0f) / 3.0f;
}

void SpectrumPanel::setView (std::shared_ptr<const MIViewState> v)
{
    view = std::move (v);
    inspected = proc.inspect (inspectFreq);
    repaint();
}

void SpectrumPanel::mouseMove (const juce::MouseEvent& e)
{
    hoverFreq = (specArea.contains (e.position) || diffArea.contains (e.position)) ? xToFreq (e.position.x) : -1.0f;
    repaint();
}

void SpectrumPanel::mouseExit (const juce::MouseEvent&) { hoverFreq = -1.0f; repaint(); }

void SpectrumPanel::mouseDown (const juce::MouseEvent& e)
{
    if (specArea.contains (e.position) || diffArea.contains (e.position))
    {
        inspectFreq = xToFreq (e.position.x);
        inspected = proc.inspect (inspectFreq);
        repaint();
    }
}

void SpectrumPanel::paint (juce::Graphics& g)
{
    paintPanel (g);

    // Rejilla de frecuencias
    g.setFont (font (10.0f));
    for (float f : { 30.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
    {
        const float x = freqToX (f);
        g.setColour (col::grid);
        g.drawVerticalLine ((int) x, specArea.getY(), specArea.getBottom());
        g.drawVerticalLine ((int) x, diffArea.getY(), diffArea.getBottom());
        g.setColour (col::dim);
        g.drawText (f >= 1000 ? juce::String (juce::roundToInt (f / 1000)) + "k" : juce::String ((int) f), (int) x - 20, (int) diffArea.getBottom() + 1, 40, 12, juce::Justification::centred);
    }

    const auto& prof = getGenreProfile (view ? view->genre : 1);

    // Bandas de análisis
    for (int k = 0; k < kNumBands; ++k)
    {
        const float x0 = freqToX (bandEdges()[(size_t) k].lo), x1 = freqToX (bandEdges()[(size_t) k].hi);
        if (k > 0)
        {
            g.setColour (col::edge);
            const float dashes[] = { 2.0f, 3.0f };
            g.drawDashedLine ({ x0, specArea.getY(), x0, specArea.getBottom() }, dashes, 2, 1.0f);
        }
        g.setColour (col::dim.withAlpha (0.8f));
        g.setFont (font (9.5f));
        g.drawFittedText (U (prof.bandLabels[(size_t) k]), juce::Rectangle<float> (x0 + 1, specArea.getY() + 2, x1 - x0 - 2, 22).toNearestInt(),
                          juce::Justification::centredTop, 2, 0.7f);
    }

    if (! view || ! view->mix || ! view->mix->valid)
    {
        g.setColour (col::dim);
        g.setFont (font (14.0f));
        g.drawFittedText (view && view->ref ? "Reproduce tu mezcla en el DAW para empezar a medir..."
                                            : U ("Arrastra una canción de referencia aquí (o pulsa Cargar) y reproduce tu mezcla"),
                          specArea.toNearestInt(), juce::Justification::centred, 2);
    }
    if (! view) return;

    const auto* mix = view->mix.get();
    const auto* ref = view->ref.get();
    const bool hasMix = mix && mix->valid, hasRef = ref && ref->valid;
    const double mixNorm = hasMix ? mix->spectralLoudness + (hasRef ? view->cmp.tonalAnchorDb : 0.0f) : 0.0;
    const double refNorm = hasRef ? ref->spectralLoudness : 0.0;

    auto pick = [&] (const AnalysisSnapshot* s, bool live) -> const std::vector<float>*
    {
        if (! s) return nullptr;
        if (live) return mode == 0 ? &s->liveTotalDb : mode == 1 ? &s->liveMidDb : &s->liveSideDb;
        return mode == 0 ? &s->curveTotalDb : mode == 1 ? &s->curveMidDb : &s->curveSideDb;
    };

    // Escala vertical
    float top = -1000.0f;
    for (auto [s, norm] : { std::pair { hasMix ? mix : nullptr, mixNorm }, std::pair { hasRef ? ref : nullptr, refNorm } })
        if (auto* v = pick (s, false))
            for (float d : *v) top = std::max (top, (float) (d - norm));
    if (top < -500.0f) top = 0.0f;
    top = std::ceil ((top + 3.0f) / 6.0f) * 6.0f;
    const float range = 60.0f;
    auto yOf = [&] (float db) { return specArea.getY() + specArea.getHeight() * juce::jlimit (0.0f, 1.0f, (top - db) / range); };

    g.setFont (font (9.5f));
    for (int i = 0; i <= 5; ++i)
    {
        const float db = top - i * 12.0f;
        const float y = yOf (db);
        g.setColour (col::grid);
        g.drawHorizontalLine ((int) y, specArea.getX(), specArea.getRight());
        g.setColour (col::dim);
        g.drawText (juce::String ((int) db), (int) specArea.getX() - 30, (int) y - 6, 26, 12, juce::Justification::centredRight);
    }

    auto makePath = [&] (const std::vector<float>& freqs, const std::vector<float>& vals, double norm)
    {
        juce::Path p;
        for (size_t i = 0; i < vals.size() && i < freqs.size(); ++i)
        {
            const float x = freqToX (freqs[i]), y = yOf ((float) (vals[i] - norm));
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };

    if (hasRef)
        if (auto* v = pick (ref, false))
        {
            auto p = makePath (ref->curveFreqs, *v, refNorm);
            auto fill = p;
            fill.lineTo (specArea.getRight(), specArea.getBottom());
            fill.lineTo (specArea.getX(), specArea.getBottom());
            fill.closeSubPath();
            g.setColour (col::ref.withAlpha (0.13f));
            g.fillPath (fill);
            g.setColour (col::ref);
            g.strokePath (p, juce::PathStrokeType (1.6f));
        }
    if (mix)
    {
        if (auto* v = pick (mix, true); v && ! v->empty())
        {
            g.setColour (col::text.withAlpha (0.28f));
            g.strokePath (makePath (mix->curveFreqs, *v, hasMix ? mixNorm : 0.0), juce::PathStrokeType (1.0f));
        }
        if (hasMix)
            if (auto* v = pick (mix, false))
            {
                g.setColour (col::mix);
                g.strokePath (makePath (mix->curveFreqs, *v, mixNorm), juce::PathStrokeType (2.0f));
            }
    }

    // Leyenda
    {
        auto lg = specArea.toNearestInt().removeFromBottom (16).withTrimmedLeft (6);
        g.setFont (font (10.5f, true));
        g.setColour (col::mix); g.drawText ("MEZCLA (integrada)", lg.removeFromLeft (120), juce::Justification::centredLeft);
        g.setColour (col::text.withAlpha (0.5f)); g.drawText ("en vivo", lg.removeFromLeft (60), juce::Justification::centredLeft);
        g.setColour (col::ref); g.drawText (hasRef ? "REF: " + view->refTrack->name : "REF", lg.removeFromLeft (300), juce::Justification::centredLeft);
    }

    // Zona de diferencia
    g.setColour (col::bg.withAlpha (0.5f));
    g.fillRect (diffArea);
    const float dRange = 12.0f;
    auto yD = [&] (float d) { return diffArea.getCentreY() - diffArea.getHeight() * 0.5f * juce::jlimit (-1.0f, 1.0f, d / dRange); };
    g.setFont (font (9.5f));
    for (float d : { -6.0f, 0.0f, 6.0f })
    {
        g.setColour (std::abs (d) < 0.01f ? col::dim : col::grid);
        g.drawHorizontalLine ((int) yD (d), diffArea.getX(), diffArea.getRight());
        g.setColour (col::dim);
        g.drawText (dbStr (d, 0), (int) diffArea.getX() - 30, (int) yD (d) - 6, 26, 12, juce::Justification::centredRight);
    }
    g.setColour (col::dim);
    g.drawText (U ("DIFERENCIA mezcla − ref"), diffArea.toNearestInt().reduced (4, 2), juce::Justification::topLeft);

    if (hasMix && hasRef && view->cmp.valid)
    {
        const auto& cmp = view->cmp;
        const auto& d = mode == 0 ? cmp.curveDiffTotal : mode == 1 ? cmp.curveDiffMid : cmp.curveDiffSide;
        juce::Path p, fill;
        for (size_t i = 0; i < d.size(); ++i)
        {
            const float x = freqToX (cmp.curveFreqs[i]), y = yD (d[i]);
            if (i == 0) { p.startNewSubPath (x, y); fill.startNewSubPath (x, yD (0)); }
            else p.lineTo (x, y);
            fill.lineTo (x, y);
        }
        if (! d.empty())
        {
            fill.lineTo (freqToX (cmp.curveFreqs.back()), yD (0));
            fill.closeSubPath();
            g.setColour (col::warn.withAlpha (0.16f));
            g.fillPath (fill);
            g.setColour (col::warn);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        }

        // Curva de corrección aplicada (lo que hace el EQ M/S del plugin)
        const auto& gains = mode == 2 ? view->current.sideGainDb : view->current.midGainDb;
        const auto fitted = CorrectionProcessor::fitGains (gains, mix->sampleRate);
        juce::Path eq;
        for (size_t i = 0; i < cmp.curveFreqs.size(); ++i)
        {
            const float f = cmp.curveFreqs[i];
            const float x = freqToX (f), y = yD ((float) CorrectionProcessor::responseDb (fitted, f, mix->sampleRate));
            if (i == 0) eq.startNewSubPath (x, y); else eq.lineTo (x, y);
        }
        g.setColour (col::ai);
        const float dashes[] = { 5.0f, 3.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, eq, dashes, 2);
        g.fillPath (dashed);
        g.setColour (col::ai);
        g.drawText (U ("- - corrección aplicada"), diffArea.toNearestInt().reduced (4, 2), juce::Justification::topRight);
    }

    // Inspector
    if (hasMix && hasRef)
    {
        const float x0 = freqToX (inspected.loHz), x1 = freqToX (inspected.hiHz);
        g.setColour (col::ai.withAlpha (0.10f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, specArea.getY(), x1, diffArea.getBottom()));
        g.setColour (col::ai.withAlpha (0.8f));
        g.drawVerticalLine ((int) freqToX (inspectFreq), specArea.getY(), diffArea.getBottom());

        auto box = juce::Rectangle<float> (specArea.getRight() - 258, specArea.getY() + 26, 252, 118);
        if (freqToX (inspectFreq) > box.getX() - 10) box.setX (specArea.getX() + 8);
        g.setColour (col::bg.withAlpha (0.92f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (col::ai.withAlpha (0.7f));
        g.drawRoundedRectangle (box, 5.0f, 1.0f);

        auto t = box.reduced (8, 5).toNearestInt();
        auto line = [&] (const juce::String& s, juce::Colour c, bool bold = false)
        {
            g.setColour (c); g.setFont (font (11.0f, bold));
            g.drawText (s, t.removeFromTop (15), juce::Justification::centredLeft);
        };
        const auto& pc = inspected;
        line ("INSPECTOR  " + hzStr (pc.freqHz) + "  (" + hzStr (pc.loHz) + U ("–") + hzStr (pc.hiHz) + ")", col::ai, true);
        if (! pc.valid) { line (U ("Sin energía suficiente en esta banda"), col::dim); }
        else
        {
            line ("Mid " + dbStr (pc.midDiffDb) + U (" dB   ·   Side ") + dbStr (pc.sideDiffDb) + " dB", col::text);
            line ("Side/Mid  " + dbStr (pc.mix.sideToMidDb, 1, false) + " / " + dbStr (pc.ref.sideToMidDb, 1, false) + " dB", col::text);
            line (U ("Correlación  ") + juce::String (pc.mix.correlation, 2) + " / " + juce::String (pc.ref.correlation, 2),
                  pc.phaseWarning ? col::crit : col::text);
            line ("> Anchura M/S: " + juce::String (juce::roundToInt (pc.widthControlPct)) + " %", col::good, true);
            line ("> EQ: Mid " + dbStr (pc.suggestedMidGainDb) + U (" · Side ") + dbStr (pc.suggestedSideGainDb) + " dB", col::good, true);
            if (pc.phaseWarning) line ("! Fase: no ensanchar esta zona", col::crit, true);
        }
    }

    if (hoverFreq > 0)
    {
        const float x = freqToX (hoverFreq);
        g.setColour (col::text.withAlpha (0.35f));
        g.drawVerticalLine ((int) x, specArea.getY(), diffArea.getBottom());
        g.setColour (col::text);
        g.setFont (font (10.5f, true));
        g.drawText (hzStr (hoverFreq), (int) x + 4, (int) specArea.getBottom() - 30, 70, 12, juce::Justification::centredLeft);
    }
}

// ============================================================================ StereoPanel

void StereoPanel::paint (juce::Graphics& g)
{
    paintPanel (g);
    auto c = content().withTrimmedTop (4);
    const auto& prof = getGenreProfile (view ? view->genre : 1);
    const bool ok = view && view->cmp.valid;

    // Correlación y balance globales
    auto meter = [&] (juce::Rectangle<int> r, const juce::String& name, float vMix, float vRef, float lo, float hi, const juce::String& unit)
    {
        g.setFont (font (10.0f, true));
        g.setColour (col::dim);
        g.drawText (name, r.removeFromLeft (70), juce::Justification::centredLeft);
        auto txt = r.removeFromRight (92);
        auto bar = r.reduced (2, 5).toFloat();
        g.setColour (col::bg);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (col::edge);
        g.drawVerticalLine ((int) (bar.getX() + bar.getWidth() * (0 - lo) / (hi - lo)), bar.getY(), bar.getBottom());
        if (! ok) return;
        auto xOf = [&] (float v) { return bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
        g.setColour (col::ref);
        g.fillRect (juce::Rectangle<float> (xOf (vRef) - 1.5f, bar.getY() - 3, 3, bar.getHeight() + 6));
        g.setColour (col::mix);
        g.fillEllipse (xOf (vMix) - 5, bar.getCentreY() - 5, 10, 10);
        g.setFont (font (10.5f));
        g.setColour (col::mix); g.drawText (juce::String (vMix, 2), txt.removeFromLeft (44), juce::Justification::centredRight);
        g.setColour (col::ref); g.drawText (juce::String (vRef, 2) + unit, txt, juce::Justification::centredRight);
    };

    meter (c.removeFromTop (20), U ("CORRELACIÓN"), ok ? view->cmp.overall.corrMix : 0, ok ? view->cmp.overall.corrRef : 0, -1.0f, 1.0f, "");
    meter (c.removeFromTop (20), "BALANCE L/R", ok ? view->cmp.overall.balanceMix : 0, ok ? view->cmp.overall.balanceRef : 0, -6.0f, 6.0f, "");
    c.removeFromTop (6);

    // Cabecera de columnas
    auto head = c.removeFromTop (14);
    g.setFont (font (9.5f, true));
    g.setColour (col::dim);
    g.drawText ("BANDA", head.removeFromLeft (96), juce::Justification::centredLeft);
    g.drawText ("CORR mezcla/ref", head.removeFromRight (104), juce::Justification::centredRight);
    g.drawText ("ANCH. % mezcla/ref", head, juce::Justification::centredLeft);

    const int rowH = c.getHeight() / kNumBands;
    for (int k = 0; k < kNumBands; ++k)
    {
        auto row = c.removeFromTop (rowH);
        if (k % 2 == 0) { g.setColour (col::panelHi.withAlpha (0.5f)); g.fillRect (row); }

        g.setFont (font (10.0f));
        g.setColour (col::text);
        auto lab = row.removeFromLeft (96);
        g.drawFittedText (U (prof.bandLabels[(size_t) k]), lab.withTrimmedLeft (3), juce::Justification::centredLeft, 1, 0.7f);
        auto corrR = row.removeFromRight (104);
        if (! ok) continue;

        const auto& b = view->cmp.bands[(size_t) k];
        auto bar = row.reduced (4, juce::jmax (2, rowH / 4)).toFloat();
        g.setColour (col::bg);
        g.fillRoundedRectangle (bar, 2.0f);
        const float scale = 60.0f;
        const float wMix = bar.getWidth() * juce::jlimit (0.0f, 1.0f, b.widthPctMix / scale);
        const float wRef = bar.getWidth() * juce::jlimit (0.0f, 1.0f, b.widthPctRef / scale);
        const bool lowZone = bandEdges()[(size_t) k].hi <= prof.monoBelowHz + 1.0f;
        g.setColour ((lowZone && b.widthPctMix > 1.0f) ? col::crit : col::mix.withAlpha (0.85f));
        g.fillRoundedRectangle (bar.withWidth (std::max (1.0f, wMix)), 2.0f);
        g.setColour (col::ref);
        g.fillRect (juce::Rectangle<float> (bar.getX() + wRef - 1.0f, bar.getY() - 2, 2.5f, bar.getHeight() + 4));

        g.setFont (font (10.0f));
        g.setColour (col::text.withAlpha (0.7f));
        g.drawText (juce::String (juce::roundToInt (b.widthPctMix)) + "/" + juce::String (juce::roundToInt (b.widthPctRef)) + "%", bar.toNearestInt().withTrimmedRight (4),
                    juce::Justification::centredRight);

        auto cc = [] (float corr) { return corr < 0.0f ? col::crit : corr < 0.3f ? col::warn : col::text; };
        g.setColour (cc (b.corrMix));
        g.drawText (juce::String (b.corrMix, 2), corrR.removeFromLeft (52), juce::Justification::centredRight);
        g.setColour (col::ref);
        g.drawText (juce::String (b.corrRef, 2), corrR, juce::Justification::centredRight);
    }
}

// ============================================================================ DynamicsPanel

void DynamicsPanel::mouseDown (const juce::MouseEvent& e)
{
    if (timelineArea.contains (e.position)) proc.jumpToDrop();
}

void DynamicsPanel::paint (juce::Graphics& g)
{
    paintPanel (g);
    auto c = content().withTrimmedTop (2);
    timelineArea = c.removeFromBottom (54).toFloat().withTrimmedTop (6);

    const auto* mix = (view && view->mix && view->mix->valid) ? view->mix.get() : nullptr;
    const auto* ref = (view && view->ref && view->ref->valid) ? view->ref.get() : nullptr;

    auto head = c.removeFromTop (16);
    g.setFont (font (9.5f, true));
    g.setColour (col::dim);
    const int numW = 52;
    const int wName = juce::jmax (90, c.getWidth() - 3 * numW);
    g.drawText ("MEDIDA", head.removeFromLeft (wName), juce::Justification::centredLeft);
    g.setColour (col::mix); g.drawText ("MEZCLA", head.removeFromLeft (numW), juce::Justification::centredRight);
    g.setColour (col::ref); g.drawText ("REF", head.removeFromLeft (numW), juce::Justification::centredRight);
    g.setColour (col::dim); g.drawText (U ("Δ"), head, juce::Justification::centredRight);

    struct Row { const char* name; float m, r, tol; int dec; };
    auto L = [] (const AnalysisSnapshot* s) { return s ? s->loud : LoudnessStats {}; };
    const auto lm = L (mix), lr = L (ref);
    const Row rows[] = {
        { "Sonoridad foco (LUFS)", lm.focusLoudness, lr.focusLoudness, 0.5f, 1 },
        { "Integrada (LUFS)",      lm.integrated,    lr.integrated,    1.0f, 1 },
        { "Short-term (LUFS)",     lm.shortTerm,     lr.maxShortTerm,  1.0f, 1 },
        { "PSR (dB)",              lm.psr,           lr.psr,           1.0f, 1 },
        { "PLR (dB)",              lm.plr,           lr.plr,           1.0f, 1 },
        { "True Peak (dBTP)",      lm.truePeak,      lr.truePeak,      0.3f, 2 },
        { "RMS (dBFS)",            lm.rms,           lr.rms,           1.0f, 1 },
        { "LRA (LU)",              lm.lra,           lr.lra,           2.0f, 1 },
        { "Punch low-end (dB)",    lm.lowEndCrest,   lr.lowEndCrest,   1.5f, 1 },
    };
    const int rowH = juce::jmax (14, c.getHeight() / (int) std::size (rows));
    int i = 0;
    for (const auto& r : rows)
    {
        auto row = c.removeFromTop (rowH);
        if (i++ % 2 == 0) { g.setColour (col::panelHi.withAlpha (0.5f)); g.fillRect (row); }
        g.setFont (font (10.5f));
        g.setColour (col::text);
        g.drawText (r.name, row.removeFromLeft (wName).withTrimmedLeft (3), juce::Justification::centredLeft);
        const bool hm = mix && r.m > -100.0f, hr = ref && r.r > -100.0f;
        g.setColour (col::mix); g.drawText (hm ? juce::String (r.m, r.dec) : U ("—"), row.removeFromLeft (numW), juce::Justification::centredRight);
        g.setColour (col::ref); g.drawText (hr ? juce::String (r.r, r.dec) : U ("—"), row.removeFromLeft (numW), juce::Justification::centredRight);
        if (hm && hr)
        {
            const float d = r.m - r.r;
            g.setColour (deltaColour (std::abs (d), r.tol));
            g.setFont (font (10.5f, true));
            g.drawText (dbStr (d, r.dec), row.withTrimmedRight (2), juce::Justification::centredRight);
        }
    }

    // Línea de tiempo de la referencia (short-term) + drop + posición
    auto tl = timelineArea;
    g.setColour (col::bg);
    g.fillRoundedRectangle (tl, 3.0f);
    if (view && view->refTrack && ! view->refTrack->analysis.full.stHistory.empty())
    {
        const auto& t = *view->refTrack;
        const auto& h = t.analysis.full.stHistory;
        const float len = (float) t.lengthSec;
        const float maxSt = t.analysis.full.loud.maxShortTerm;
        auto xOf = [&] (double sec) { return tl.getX() + tl.getWidth() * (float) juce::jlimit (0.0, 1.0, sec / len); };
        auto yOf = [&] (float st) { return tl.getBottom() - tl.getHeight() * juce::jlimit (0.0f, 1.0f, (st - (maxSt - 30.0f)) / 32.0f); };

        g.setColour (col::ai.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (t.analysis.dropStartSec), tl.getY(), xOf (t.analysis.dropEndSec), tl.getBottom()));

        juce::Path p;
        p.startNewSubPath (tl.getX(), tl.getBottom());
        for (size_t k = 0; k < h.size(); k += 2)
            p.lineTo (xOf ((double) (k + 30) * 0.1 - 1.5), yOf (h[k]));
        p.lineTo (xOf (len), tl.getBottom());
        p.closeSubPath();
        g.setColour (col::ref.withAlpha (0.45f));
        g.fillPath (p);

        g.setColour (col::text);
        const float px = xOf (proc.getRefPositionSec());
        g.drawVerticalLine ((int) px, tl.getY(), tl.getBottom());
        g.setFont (font (9.5f));
        g.setColour (col::ai);
        g.drawText ("DROP (clic = ir al drop)", tl.toNearestInt().reduced (4, 2), juce::Justification::topLeft);
        g.setColour (col::dim);
        g.drawText ("Level match ref: " + dbStr (view->refGainDb) + " dB", tl.toNearestInt().reduced (4, 2), juce::Justification::topRight);
    }
}

// ============================================================================ RecommendationsPanel

namespace
{
class AISettingsComponent : public juce::Component
{
public:
    explicit AISettingsComponent (LocalAISettings& s) : settings (s)
    {
        addAndMakeVisible (enable);
        enable.setToggleState (s.enabled, juce::dontSendNotification);
        enable.onClick = [this] { settings.enabled = enable.getToggleState(); };

        for (auto* e : { &endpoint, &model })
        {
            addAndMakeVisible (*e);
            e->setFont (font (12.0f));
        }
        endpoint.setText (s.endpoint, false);
        model.setText (s.model, false);
        endpoint.onTextChange = [this] { settings.endpoint = endpoint.getText().trim(); updateWarning(); };
        model.onTextChange = [this] { settings.model = model.getText().trim(); };

        addAndMakeVisible (style);
        style.addItemList ({ "Ollama (/api/generate)", "OpenAI-compatible local (LM Studio, llama.cpp)" }, 1);
        style.setSelectedItemIndex (s.apiStyle, juce::dontSendNotification);
        style.onChange = [this]
        {
            settings.apiStyle = style.getSelectedItemIndex();
            if (settings.apiStyle == 1 && endpoint.getText().contains ("11434"))
                endpoint.setText ("http://127.0.0.1:1234/v1/chat/completions", true);
            else if (settings.apiStyle == 0 && endpoint.getText().contains ("/v1/"))
                endpoint.setText ("http://127.0.0.1:11434/api/generate", true);
        };

        addAndMakeVisible (info);
        info.setJustificationType (juce::Justification::topLeft);
        info.setFont (font (11.5f));
        updateWarning();
        setSize (440, 230);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        enable.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        style.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        endpoint.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        model.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        info.setBounds (r);
    }

private:
    void updateWarning()
    {
        const bool local = LocalAIClient::isLocalEndpoint (endpoint.getText());
        info.setColour (juce::Label::textColourId, local ? col::dim : col::crit);
        info.setText (local ? U ("Opcional. El motor DSP funciona sin IA. Solo se envían medidas numéricas "
                                 "(nunca audio) a un modelo que corre en ESTE ordenador. Ej.: instala Ollama y ejecuta "
                                 "'ollama pull llama3.1:8b'.")
                            : U ("Dirección no local: bloqueada por privacidad. Usa localhost o 127.0.0.1."),
                      juce::dontSendNotification);
    }

    LocalAISettings& settings;
    juce::ToggleButton enable { "Activar IA local (opcional)" };
    juce::TextEditor endpoint, model;
    juce::ComboBox style;
    juce::Label info;
};
} // namespace

RecommendationsPanel::RecommendationsPanel (MixIntelligenceProcessor& p)
    : Panel (U ("RECOMENDACIONES  ·  MOTOR LOCAL")), proc (p)
{
    addAndMakeVisible (list);
    list.setModel (this);
    list.setRowHeight (22);
    list.setColour (juce::ListBox::outlineColourId, col::edge);
    list.setOutlineThickness (1);

    addAndMakeVisible (detail);
    detail.setMultiLine (true, true);
    detail.setReadOnly (true);
    detail.setScrollbarsShown (true);
    detail.setFont (font (12.0f));
    detail.setText (U ("Selecciona una recomendación para ver la explicación. Marca/desmarca con la casilla y pulsa \"Aplicar marcadas\"."));

    for (auto* b : { &applyMarked, &applyAll, &undo, &resetEq, &report, &askAi, &aiSettings })
        addAndMakeVisible (*b);
    applyMarked.setColour (juce::TextButton::buttonColourId, col::ai.withAlpha (0.35f));
    applyAll.setColour (juce::TextButton::buttonColourId, col::ai.withAlpha (0.55f));

    applyMarked.onClick = [this] { auto ids = checkedIds(); if (! ids.empty()) proc.applyRecommendations (ids); };
    applyAll.onClick    = [this] { proc.applyRecommendations ({}); };
    undo.onClick        = [this] { proc.undoCorrection(); };
    resetEq.onClick     = [this] { proc.resetCorrection(); };
    report.onClick      = [this] { showingFreeText = true; detail.setText (proc.buildReport(), false); };
    askAi.onClick       = [this] { askAI(); };
    aiSettings.onClick  = [this] { showAISettings(); };
}

void RecommendationsPanel::resized()
{
    auto c = content();
    c.removeFromTop (34);                       // puntuación
    auto buttons = c.removeFromBottom (c.getHeight() * 38 / 100);
    list.setBounds (c);
    buttons.removeFromTop (6);
    auto row1 = buttons.removeFromTop (24);
    const int w1 = row1.getWidth() / 4;
    applyMarked.setBounds (row1.removeFromLeft (w1).reduced (2, 0));
    applyAll.setBounds (row1.removeFromLeft (w1).reduced (2, 0));
    undo.setBounds (row1.removeFromLeft (w1).reduced (2, 0));
    resetEq.setBounds (row1.reduced (2, 0));
    buttons.removeFromTop (4);
    auto row2 = buttons.removeFromTop (24);
    report.setBounds (row2.removeFromLeft (row2.getWidth() / 4).reduced (2, 0));
    aiSettings.setBounds (row2.removeFromRight (60).reduced (2, 0));
    askAi.setBounds (row2.reduced (2, 0));
    buttons.removeFromTop (4);
    detail.setBounds (buttons);
}

void RecommendationsPanel::paint (juce::Graphics& g)
{
    paintPanel (g);
    auto c = content().removeFromTop (30);
    if (! view || ! view->recs.valid)
    {
        g.setFont (font (12.0f));
        g.setColour (col::dim);
        g.drawText (view && view->ref ? "Midiendo la mezcla..." : "Esperando referencia y mezcla", c, juce::Justification::centredLeft);
        return;
    }
    const auto& r = view->recs;
    const auto sc = r.matchScore;
    g.setFont (font (26.0f, true));
    g.setColour (sc > 80 ? col::good : sc > 60 ? col::warn : col::crit);
    g.drawText (juce::String (juce::roundToInt (sc)), c.removeFromLeft (46), juce::Justification::centredLeft);
    g.setFont (font (10.0f, true));
    g.setColour (col::dim);
    g.drawFittedText ("SIMILITUD\n/ 100", c.removeFromLeft (70), juce::Justification::centredLeft, 2);

    auto bar = [&] (juce::Rectangle<int> b, const juce::String& n, float v)
    {
        g.setColour (col::dim);
        g.setFont (font (9.5f, true));
        g.drawText (n, b.removeFromTop (12), juce::Justification::centredLeft);
        auto rr = b.reduced (0, 3).toFloat();
        g.setColour (col::bg); g.fillRoundedRectangle (rr, 2.0f);
        g.setColour (v > 80 ? col::good : v > 60 ? col::warn : col::crit);
        g.fillRoundedRectangle (rr.withWidth (rr.getWidth() * v / 100.0f), 2.0f);
    };
    const int w = c.getWidth() / 3;
    bar (c.removeFromLeft (w).reduced (4, 0), "TONAL", r.tonalScore);
    bar (c.removeFromLeft (w).reduced (4, 0), U ("ESTÉREO"), r.stereoScore);
    bar (c.reduced (4, 0), U ("DINÁMICA"), r.dynamicsScore);
}

void RecommendationsPanel::setView (std::shared_ptr<const MIViewState> v)
{
    view = std::move (v);
    items = (view && view->recs.valid) ? view->recs.recs : std::vector<Recommendation> {};
    list.updateContent();

    int sel = -1;
    for (int i = 0; i < (int) items.size(); ++i)
        if (keyOf (items[(size_t) i]) == selectedKey) sel = i;
    if (sel >= 0 && list.getSelectedRow() != sel)
        list.selectRow (sel, true, true);
    else if (sel < 0 && list.getSelectedRow() >= 0)
        list.deselectAllRows();
    if (! showingFreeText && sel >= 0) showDetail();
    list.repaint();
    repaint (content().removeFromTop (34));
}

int RecommendationsPanel::getNumRows() { return (int) items.size(); }

void RecommendationsPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) items.size()) return;
    const auto& r = items[(size_t) row];
    g.fillAll (selected ? col::ai.withAlpha (0.22f) : (row % 2 ? col::panel : col::bg));

    const auto sevCol = r.severity == Severity::Critical ? col::crit
                      : r.severity == Severity::Warning ? col::warn
                      : r.severity == Severity::Suggestion ? col::mix : col::dim;
    g.setColour (sevCol);
    g.fillRect (0, 0, 3, h);

    if (r.applicable)
    {
        const bool on = unchecked.count (keyOf (r)) == 0;
        auto box = juce::Rectangle<float> (8, (h - 12) * 0.5f, 12, 12);
        g.setColour (col::edge); g.drawRoundedRectangle (box, 2, 1.2f);
        if (on) { g.setColour (col::ai); g.fillRoundedRectangle (box.reduced (2.5f), 1.5f); }
    }
    else
    {
        g.setColour (col::dim);
        g.setFont (font (11.0f, true));
        g.drawText ("i", 8, 0, 12, h, juce::Justification::centred);
    }
    g.setColour (col::text);
    g.setFont (font (12.0f, r.severity >= Severity::Warning));
    g.drawText (juce::String::fromUTF8 (r.title.c_str()), 26, 0, w - 30, h, juce::Justification::centredLeft, true);
}

void RecommendationsPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= (int) items.size()) return;
    const auto& r = items[(size_t) row];
    if (r.applicable && e.x < 24)
    {
        const auto k = keyOf (r);
        if (unchecked.count (k)) unchecked.erase (k); else unchecked.insert (k);
        list.repaintRow (row);
    }
}

void RecommendationsPanel::selectedRowsChanged (int row)
{
    if (row < 0 || row >= (int) items.size()) return;
    const auto k = keyOf (items[(size_t) row]);
    if (k != selectedKey) showingFreeText = false;
    selectedKey = k;
    showDetail();
}

void RecommendationsPanel::showDetail()
{
    const int row = list.getSelectedRow();
    if (row < 0 || row >= (int) items.size()) return;
    const auto& r = items[(size_t) row];
    juce::String s = juce::String::fromUTF8 (r.title.c_str()) + "\n\n" + juce::String::fromUTF8 (r.detail.c_str());
    s << "\n\nConfianza: " << juce::String (juce::roundToInt (r.confidence * 100.0f)) << " %"
      << (r.applicable ? U ("  ·  Aplicable con el EQ M/S del plugin") : U ("  ·  Consejo de producción"));
    if (detail.getText() != s) detail.setText (s, false);
}

std::vector<int> RecommendationsPanel::checkedIds() const
{
    std::vector<int> ids;
    for (const auto& r : items)
        if (r.applicable && unchecked.count (keyOf (r)) == 0) ids.push_back (r.id);
    return ids;
}

void RecommendationsPanel::askAI()
{
    const auto prompt = proc.buildAIPrompt ({});
    if (prompt.isEmpty())
    {
        detail.setText ("Primero carga una referencia y reproduce tu mezcla.", false);
        return;
    }
    showingFreeText = true;
    detail.setText ("Consultando el modelo local (" + proc.aiSettings.model + U (")...\nNingún dato sale de este ordenador."), false);
    juce::Component::SafePointer<RecommendationsPanel> safe (this);
    proc.aiClient.request (proc.aiSettings, prompt, [safe] (bool ok, juce::String text)
    {
        if (safe == nullptr) return;
        safe->showingFreeText = true;
        safe->detail.setText ((ok ? U ("EXPLICACIÓN (IA local)\n\n") : "IA local no disponible:\n") + text
                              + (ok ? "" : U ("\n\nPuedes usar \"Informe\": el motor DSP genera la explicación sin IA.")), false);
    });
}

void RecommendationsPanel::showAISettings()
{
    auto c = std::make_unique<AISettingsComponent> (proc.aiSettings);
    juce::CallOutBox::launchAsynchronously (std::move (c), aiSettings.getScreenBounds(), nullptr);
}

// ============================================================================ CorrectionPanel

CorrectionPanel::CorrectionPanel (MixIntelligenceProcessor& p)
    : Panel (U ("CORRECCIÓN M/S EN TIEMPO REAL  ·  EQ Mid / EQ Side (= anchura) por banda")), proc (p)
{
    auto& s = proc.apvts;
    for (int k = 0; k < kNumBands; ++k)
    {
        for (auto* sl : { &mid[(size_t) k], &side[(size_t) k] })
        {
            sl->setSliderStyle (juce::Slider::LinearBarVertical);
            sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            sl->setDoubleClickReturnValue (true, 0.0);
            sl->setPopupDisplayEnabled (true, true, this);
            addAndMakeVisible (*sl);
        }
        mid[(size_t) k].setColour (juce::Slider::trackColourId, col::ai.withAlpha (0.75f));
        side[(size_t) k].setColour (juce::Slider::trackColourId, col::mix.withAlpha (0.6f));
        midAtt[(size_t) k]  = std::make_unique<SA> (s, params::midGain (k), mid[(size_t) k]);
        sideAtt[(size_t) k] = std::make_unique<SA> (s, params::sideGain (k), side[(size_t) k]);
    }

    for (auto* k : { &monoHz, &balance, &outGain, &amount })
    {
        k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 14);
        addAndMakeVisible (*k);
    }
    monoHzAtt  = std::make_unique<SA> (s, params::bassMonoHz, monoHz);
    balanceAtt = std::make_unique<SA> (s, params::balance, balance);
    outAtt     = std::make_unique<SA> (s, params::outGain, outGain);
    amountAtt  = std::make_unique<SA> (s, params::corrAmount, amount);
    balance.setDoubleClickReturnValue (true, 0.0);
    outGain.setDoubleClickReturnValue (true, 0.0);

    addAndMakeVisible (monoOn);
    addAndMakeVisible (enabled);
    monoAtt    = std::make_unique<BA> (s, params::bassMono, monoOn);
    enabledAtt = std::make_unique<BA> (s, params::corrEnabled, enabled);
}

void CorrectionPanel::setView (std::shared_ptr<const MIViewState> v)
{
    view = std::move (v);
    repaint (bandsArea);
}

void CorrectionPanel::resized()
{
    auto c = content().withTrimmedTop (4);
    auto right = c.removeFromRight (260);
    c.removeFromBottom (12);
    bandsArea = c;

    const int colW = c.getWidth() / kNumBands;
    for (int k = 0; k < kNumBands; ++k)
    {
        auto cr = c.removeFromLeft (colW).reduced (3, 0);
        cr.removeFromTop (14);       // valores
        cr.removeFromBottom (40);    // etiquetas
        const int half = cr.getWidth() / 2;
        mid[(size_t) k].setBounds (cr.removeFromLeft (half).reduced (1, 0));
        side[(size_t) k].setBounds (cr.reduced (1, 0));
    }

    right.removeFromLeft (10);
    auto top = right.removeFromTop (24);
    enabled.setBounds (top.removeFromLeft (130));
    monoOn.setBounds (top);
    const int kw = right.getWidth() / 2, kh = right.getHeight() / 2;
    auto r1 = right.removeFromTop (kh);
    monoHz.setBounds (r1.removeFromLeft (kw).reduced (6, 4).withTrimmedTop (12));
    balance.setBounds (r1.reduced (6, 4).withTrimmedTop (12));
    outGain.setBounds (right.removeFromLeft (kw).reduced (6, 4).withTrimmedTop (12));
    amount.setBounds (right.reduced (6, 4).withTrimmedTop (12));
}

void CorrectionPanel::paint (juce::Graphics& g)
{
    paintPanel (g);
    const auto& prof = getGenreProfile (view ? view->genre : 1);
    const int colW = bandsArea.getWidth() / kNumBands;
    for (int k = 0; k < kNumBands; ++k)
    {
        auto cr = bandsArea.withX (bandsArea.getX() + k * colW).withWidth (colW).reduced (3, 0);
        const float m = (float) mid[(size_t) k].getValue(), s = (float) side[(size_t) k].getValue();

        g.setFont (font (9.5f, true));
        g.setColour (col::ai);
        g.drawText (dbStr (m, 1), cr.withHeight (13).withWidth (cr.getWidth() / 2), juce::Justification::centred);
        g.setColour (col::mix);
        g.drawText (dbStr (s, 1), cr.withHeight (13).withTrimmedLeft (cr.getWidth() / 2), juce::Justification::centred);

        auto lab = cr.removeFromBottom (40);
        g.setColour (col::text);
        g.setFont (font (9.5f));
        g.drawFittedText (U (prof.bandLabels[(size_t) k]), lab.removeFromTop (14), juce::Justification::centred, 1, 0.6f);
        g.setColour (col::dim);
        g.drawText (hzStr (bandCenter (k)), lab.removeFromTop (12), juce::Justification::centred);
        const float w = (float) (100.0 * dbToAmp (s - m));
        g.setColour (std::abs (w - 100.0f) < 0.5f ? col::dim : col::ai);
        g.drawText (juce::String (juce::roundToInt (w)) + "%", lab, juce::Justification::centred);
    }
    g.setFont (font (10.0f, true));
    g.setColour (col::dim);
    for (auto [k, name] : { std::pair<juce::Slider*, const char*> { &monoHz, "BASS MONO (Hz)" }, { &balance, "BALANCE L/R (dB)" },
                            { &outGain, "SALIDA (dB)" }, { &amount, "CANTIDAD (%)" } })
        g.drawText (name, k->getBounds().withY (k->getY() - 13).withHeight (13), juce::Justification::centred);

    g.setFont (font (9.5f));
    g.setColour (col::dim);
    g.drawText ("M = Mid (tono)   S = Side (anchura).  % = anchura resultante.  Doble clic = 0 dB",
                bandsArea.withY (bandsArea.getBottom() + 1).withHeight (12), juce::Justification::centredLeft);
}
} // namespace mi::ui
