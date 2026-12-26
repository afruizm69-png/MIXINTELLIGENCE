#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mi;

MixIntelligenceProcessor::MixIntelligenceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MIXINTELLIGENCE", params::createLayout())
{
    corrRefs.init (apvts);
    pMonitor     = apvts.getRawParameterValue (params::monitor);
    pLevelMatch  = apvts.getRawParameterValue (params::levelMatch);
    pFocus       = apvts.getRawParameterValue (params::focus);
    pPlayMode    = apvts.getRawParameterValue (params::playMode);
    pCorrEnabled = apvts.getRawParameterValue (params::corrEnabled);
    pCorrAmount  = apvts.getRawParameterValue (params::corrAmount);
    pGenre       = apvts.getRawParameterValue (params::genre);

    library.addChangeListener (this);
    view = std::make_shared<MIViewState>();
    startTimerHz (5);
}

MixIntelligenceProcessor::~MixIntelligenceProcessor()
{
    stopTimer();
    library.removeChangeListener (this);
}

bool MixIntelligenceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MixIntelligenceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate;
    correction.prepare (sampleRate);
    mixEngine.prepare (sampleRate);
    library.setHostRate (sampleRate);
    refBuffer.setSize (2, std::max (512, samplesPerBlock), false, true, false);

    for (auto* s : { &mixFade, &refFade })
        s->reset (sampleRate, 0.015);
    refGainSmoothed.reset (sampleRate, 0.05);
    const bool ref = pMonitor->load() > 0.5f;
    mixFade.setCurrentAndTargetValue (ref ? 0.0f : 1.0f);
    refFade.setCurrentAndTargetValue (ref ? 1.0f : 0.0f);
    refGainSmoothed.setCurrentAndTargetValue ((float) dbToAmp (refGainDb.load()));
}

void MixIntelligenceProcessor::releaseResources()
{
    mixEngine.release();
}

void MixIntelligenceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || numSamples == 0) return;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // 1. Corrección (aplicación de recomendaciones)
    correction.setSettings (corrRefs.read(), pCorrAmount->load() * 0.01f, pCorrEnabled->load() > 0.5f);
    correction.process (L, R, numSamples);

    // 2. Análisis de la mezcla (post-corrección) en segundo plano
    mixEngine.setFocus ((FocusMode) (int) pFocus->load());
    mixEngine.push (L, R, numSamples);

    // 3. Transporte del host
    bool playing = true;
    juce::int64 hostPos = 0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto t = pos->getTimeInSamples()) hostPos = *t;
        }

    // 4. A/B con fundido y level-match
    const bool monitorRef = pMonitor->load() > 0.5f;
    mixFade.setTargetValue (monitorRef ? 0.0f : 1.0f);
    refFade.setTargetValue (monitorRef ? 1.0f : 0.0f);
    refGainSmoothed.setTargetValue (pLevelMatch->load() > 0.5f ? (float) dbToAmp (refGainDb.load()) : 1.0f);

    const int cap = refBuffer.getNumSamples();
    for (int start = 0; start < numSamples; start += cap)
    {
        const int n = std::min (cap, numSamples - start);
        float* rl = refBuffer.getWritePointer (0);
        float* rr = refBuffer.getWritePointer (1);
        renderReference (rl, rr, n, playing, hostPos + start);

        for (int i = 0; i < n; ++i)
        {
            const float gm = mixFade.getNextValue();
            const float gr = refFade.getNextValue() * refGainSmoothed.getNextValue();
            L[start + i] = L[start + i] * gm + rl[i] * gr;
            R[start + i] = R[start + i] * gm + rr[i] * gr;
        }
    }
}

void MixIntelligenceProcessor::renderReference (float* outL, float* outR, int numSamples, bool hostPlaying, juce::int64 hostPos)
{
    juce::FloatVectorOperations::clear (outL, numSamples);
    juce::FloatVectorOperations::clear (outR, numSamples);

    const juce::SpinLock::ScopedTryLockType sl (refLock);
    if (! sl.isLocked() || activeTrack == nullptr) return;
    const auto& t = *activeTrack;
    if (std::abs (t.playRate - currentRate) > 0.5 || t.play.getNumSamples() == 0) return;

    const juce::int64 len = t.play.getNumSamples();
    const int mode = (int) pPlayMode->load();
    juce::int64 loopStart = 0, loopEnd = len;
    if (mode == 1) { loopStart = t.dropStart; loopEnd = t.dropEnd; }

    auto pos = (juce::int64) refReadPos;
    if (mode != lastPlayMode)
    {
        pos = (mode == 1) ? t.dropStart : 0;
        lastPlayMode = mode;
    }
    if (jumpToDropRequested.exchange (false))
        pos = t.dropStart;
    if (mode == 2) pos = ((hostPos % len) + len) % len;      // sincronizado con la línea de tiempo
    if (pos < loopStart || pos >= loopEnd) pos = loopStart;

    if (! hostPlaying)
    {
        refPosSecAtomic = (double) pos / currentRate;
        refReadPos = (double) pos;
        return;
    }

    const float* srcL = t.play.getReadPointer (0);
    const float* srcR = t.play.getReadPointer (1);
    int done = 0;
    while (done < numSamples)
    {
        const int n = (int) std::min<juce::int64> (numSamples - done, loopEnd - pos);
        std::copy_n (srcL + pos, n, outL + done);
        std::copy_n (srcR + pos, n, outR + done);
        done += n;
        pos += n;
        if (pos >= loopEnd) pos = loopStart;
    }
    refReadPos = (double) pos;
    refPosSecAtomic = (double) pos / currentRate;
}

// ============================================================================ Estado / vista

void MixIntelligenceProcessor::refreshActiveTrack()
{
    auto t = library.get (activeSlot.load());
    std::shared_ptr<const ReferenceTrack> old;
    {
        const juce::SpinLock::ScopedLockType sl (refLock);
        if (t == activeTrack) return;
        const bool sameFile = t && activeTrack && t->file == activeTrack->file;
        old = std::move (activeTrack);
        activeTrack = t;
        if (! sameFile) { lastPlayMode = -1; refReadPos = 0; }
        else if (old && old->playRate > 0 && t) refReadPos = refReadPos * t->playRate / old->playRate;
    }
    // 'old' se destruye aquí, en el hilo de mensajes
}

void MixIntelligenceProcessor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshActiveTrack();
}

void MixIntelligenceProcessor::timerCallback()
{
    refreshActiveTrack();

    auto v = std::make_shared<MIViewState>();
    v->mix = mixEngine.getSnapshot();
    v->refTrack = library.get (activeSlot.load());
    v->focus = (FocusMode) (int) pFocus->load();
    v->genre = (int) pGenre->load();
    v->current = corrRefs.read();

    if (v->refTrack)
        v->ref = std::shared_ptr<const AnalysisSnapshot> (v->refTrack, &v->refTrack->snapshot (v->focus));

    if (v->mix && v->ref && v->mix->valid && v->ref->valid)
    {
        v->cmp = ComparisonEngine::compare (*v->mix, *v->ref);
        v->recs = RecommendationEngine::analyse (v->cmp, *v->mix, *v->ref, getGenreProfile (v->genre), v->current);
    }

    // Level match: la referencia se reproduce a la sonoridad de la mezcla (en el mismo foco)
    if (v->ref && v->ref->valid)
    {
        float mixL = -144.0f;
        if (v->mix)
            mixL = v->mix->loud.focusLoudness > -70.0f ? v->mix->loud.focusLoudness : v->mix->loud.shortTerm;
        if (mixL > -70.0f)
            refGainDb = std::clamp (mixL - v->ref->loud.focusLoudness, -30.0f, 12.0f);
    }
    v->refGainDb = refGainDb.load();

    std::lock_guard<std::mutex> g (viewLock);
    view = std::move (v);
}

std::shared_ptr<const MIViewState> MixIntelligenceProcessor::getView() const
{
    std::lock_guard<std::mutex> g (viewLock);
    return view;
}

PointComparison MixIntelligenceProcessor::inspect (float freqHz, float octaves) const
{
    auto v = getView();
    if (! v || ! v->mix || ! v->ref) return {};
    return ComparisonEngine::compareAt (*v->mix, *v->ref, freqHz, octaves);
}

void MixIntelligenceProcessor::setActiveSlot (int slot)
{
    activeSlot = juce::jlimit (0, ReferenceLibrary::kSlots - 1, slot);
    refreshActiveTrack();
    timerCallback();
}

void MixIntelligenceProcessor::loadReference (int slot, const juce::File& f)
{
    library.load (slot, f);
    setActiveSlot (slot);
}

void MixIntelligenceProcessor::clearReference (int slot)
{
    library.clear (slot);
    refreshActiveTrack();
}

double MixIntelligenceProcessor::getRefPositionSec() const { return refPosSecAtomic.load(); }
void MixIntelligenceProcessor::jumpToDrop() { jumpToDropRequested = true; }

// ============================================================================ Aplicar recomendaciones

void MixIntelligenceProcessor::applyRecommendations (const std::vector<int>& ids)
{
    auto v = getView();
    if (! v || ! v->recs.valid) return;

    auto s = corrRefs.read();
    undoStack.push_back (s);
    if (undoStack.size() > 32) undoStack.erase (undoStack.begin());

    for (const auto& r : v->recs.recs)
        if (r.applicable && (ids.empty() || std::find (ids.begin(), ids.end(), r.id) != ids.end()))
            RecommendationEngine::apply (r, s);

    params::writeSettings (apvts, s);
    if (auto* p = apvts.getParameter (params::corrEnabled))
        p->setValueNotifyingHost (1.0f);
    mixEngine.requestReset();     // volver a medir con la corrección aplicada
}

void MixIntelligenceProcessor::undoCorrection()
{
    if (undoStack.empty()) return;
    params::writeSettings (apvts, undoStack.back());
    undoStack.pop_back();
    mixEngine.requestReset();
}

void MixIntelligenceProcessor::resetCorrection()
{
    undoStack.push_back (corrRefs.read());
    params::writeSettings (apvts, CorrectionSettings {});
    mixEngine.requestReset();
}

juce::String MixIntelligenceProcessor::buildReport() const
{
    auto v = getView();
    if (! v || ! v->mix || ! v->ref) return "Carga una referencia y reproduce tu mezcla para generar el informe.";
    return ExplanationBuilder::buildReport (v->recs, v->cmp, *v->mix, *v->ref, getGenreProfile (v->genre));
}

juce::String MixIntelligenceProcessor::buildAIPrompt (const juce::String& question) const
{
    auto v = getView();
    if (! v || ! v->mix || ! v->ref) return {};
    return ExplanationBuilder::buildLLMPrompt (v->recs, v->cmp, *v->mix, *v->ref, getGenreProfile (v->genre), question.toStdString());
}

// ============================================================================ Persistencia

void MixIntelligenceProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree refs ("References");
    refs.setProperty ("activeSlot", activeSlot.load(), nullptr);
    for (int i = 0; i < ReferenceLibrary::kSlots; ++i)
    {
        const auto path = library.getPath (i);
        if (path.isNotEmpty())
        {
            juce::ValueTree s ("Slot");
            s.setProperty ("index", i, nullptr);
            s.setProperty ("path", path, nullptr);
            refs.appendChild (s, nullptr);
        }
    }
    state.appendChild (refs, nullptr);

    juce::ValueTree ai ("LocalAI");
    ai.setProperty ("enabled", aiSettings.enabled, nullptr);
    ai.setProperty ("endpoint", aiSettings.endpoint, nullptr);
    ai.setProperty ("model", aiSettings.model, nullptr);
    ai.setProperty ("apiStyle", aiSettings.apiStyle, nullptr);
    state.appendChild (ai, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MixIntelligenceProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;

    auto refs = state.getChildWithName ("References");
    auto ai = state.getChildWithName ("LocalAI");
    state.removeChild (refs, nullptr);
    state.removeChild (ai, nullptr);
    apvts.replaceState (state);

    if (ai.isValid())
    {
        aiSettings.enabled  = ai.getProperty ("enabled", false);
        aiSettings.endpoint = ai.getProperty ("endpoint", aiSettings.endpoint).toString();
        aiSettings.model    = ai.getProperty ("model", aiSettings.model).toString();
        aiSettings.apiStyle = ai.getProperty ("apiStyle", 0);
    }

    if (refs.isValid())
    {
        for (auto s : refs)
        {
            const juce::File f (s.getProperty ("path").toString());
            const int idx = s.getProperty ("index", -1);
            if (idx >= 0 && f.existsAsFile() && library.getPath (idx) != f.getFullPathName())
                library.load (idx, f);
        }
        activeSlot = (int) refs.getProperty ("activeSlot", 0);
    }
}

juce::AudioProcessorEditor* MixIntelligenceProcessor::createEditor()
{
    return new MixIntelligenceEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MixIntelligenceProcessor();
}
