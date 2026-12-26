#include "PluginEditor.h"

using namespace mi;
using namespace mi::ui;

MixIntelligenceEditor::MixIntelligenceEditor (MixIntelligenceProcessor& p)
    : AudioProcessorEditor (p), proc (p), spectrum (p), dynamics (p), recs (p), correction (p)
{
    setLookAndFeel (&lnf);

    // A/B
    for (auto* b : { &mixBtn, &refBtn })
    {
        addAndMakeVisible (*b);
        b->setClickingTogglesState (false);
    }
    mixBtn.setColour (juce::TextButton::buttonOnColourId, col::mix);
    refBtn.setColour (juce::TextButton::buttonOnColourId, col::ref);
    mixBtn.onClick = [this] { setMonitor (false); };
    refBtn.onClick = [this] { setMonitor (true); };

    // Slots de referencia
    for (int i = 0; i < ReferenceLibrary::kSlots; ++i)
    {
        auto& b = slotBtns[(size_t) i];
        addAndMakeVisible (b);
        b.setButtonText (juce::String (i + 1));
        b.setColour (juce::TextButton::buttonOnColourId, col::ref.withAlpha (0.85f));
        b.onClick = [this, i]
        {
            if (juce::ModifierKeys::currentModifiers.isPopupMenu()) { slotMenu (i); return; }
            const auto st = proc.getLibrary().getStatus (i);
            if (st.state == SlotStatus::Empty) chooseFile (i);
            else proc.setActiveSlot (i);
        };
        b.setTooltip ("Clic: seleccionar / cargar. Clic derecho: opciones.");
    }

    for (auto* b : { &loadBtn, &dropBtn, &resetBtn })
        addAndMakeVisible (*b);
    loadBtn.onClick  = [this] { chooseFile (proc.getActiveSlot()); };
    dropBtn.onClick  = [this] { proc.jumpToDrop(); };
    resetBtn.onClick = [this] { proc.resetMixAnalysis(); };

    addAndMakeVisible (levelMatch);
    lmAtt = std::make_unique<BA> (proc.apvts, params::levelMatch, levelMatch);

    auto setupCombo = [this] (juce::ComboBox& box, juce::Label& lbl, const juce::String& text, const juce::String& paramId, std::unique_ptr<CA>& att)
    {
        addAndMakeVisible (box);
        addAndMakeVisible (lbl);
        lbl.setText (text, juce::dontSendNotification);
        lbl.setFont (font (10.5f, true));
        lbl.setColour (juce::Label::textColourId, col::dim);
        lbl.setJustificationType (juce::Justification::centredRight);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (paramId)))
            box.addItemList (c->choices, 1);
        att = std::make_unique<CA> (proc.apvts, paramId, box);
    };
    setupCombo (genreBox, genreLbl, U ("GÉNERO"), params::genre, genreAtt);
    setupCombo (focusBox, focusLbl, "COMPARAR", params::focus, focusAtt);
    setupCombo (playBox,  playLbl,  U ("REPRODUCCIÓN REF"), params::playMode, playAtt);

    addAndMakeVisible (spectrum);
    addAndMakeVisible (stereo);
    addAndMakeVisible (dynamics);
    addAndMakeVisible (recs);
    addAndMakeVisible (correction);

    setResizable (true, true);
    setResizeLimits (1150, 760, 2400, 1500);
    setSize (1400, 880);
    startTimerHz (12);
    timerCallback();
}

MixIntelligenceEditor::~MixIntelligenceEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MixIntelligenceEditor::setMonitor (bool ref)
{
    if (auto* p = proc.apvts.getParameter (params::monitor))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (ref ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
}

void MixIntelligenceEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);

    auto header = getLocalBounds().removeFromTop (kHeaderH).reduced (12, 8);
    auto logo = header.removeFromLeft (230);
    auto title = logo.removeFromTop (30);
    g.setColour (col::text);
    g.setFont (font (23.0f, true));
    g.drawText ("MIX", title.removeFromLeft (52), juce::Justification::centredLeft);
    g.setColour (col::ai);
    g.drawText ("INTELLIGENCE", title, juce::Justification::centredLeft);
    g.setFont (font (10.5f, true));
    g.setColour (col::good.withAlpha (0.85f));
    g.drawText (U ("ANÁLISIS 100% LOCAL  ·  PRIVADO"), logo.removeFromTop (16), juce::Justification::centredLeft);

    // Línea de estado
    auto status = getLocalBounds().removeFromTop (kHeaderH).withTrimmedTop (kHeaderH - 22).reduced (12, 3);
    g.setColour (col::dim);
    g.setFont (font (11.0f));
    g.drawText (statusText, status, juce::Justification::centredLeft);

    g.setColour (col::edge);
    g.drawHorizontalLine (kHeaderH, 0.0f, (float) getWidth());

    if (dragHover)
    {
        g.setColour (col::ref.withAlpha (0.15f));
        g.fillAll();
        g.setColour (col::ref);
        g.drawRect (getLocalBounds(), 3);
        g.setFont (font (22.0f, true));
        g.drawText ("Suelta para cargar como referencia", getLocalBounds(), juce::Justification::centred);
    }
}

void MixIntelligenceEditor::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (kHeaderH).reduced (12, 8);
    header.removeFromLeft (240);

    auto row1 = header.removeFromTop (40);
    mixBtn.setBounds (row1.removeFromLeft (150).reduced (2));
    refBtn.setBounds (row1.removeFromLeft (170).reduced (2));
    row1.removeFromLeft (16);
    for (auto& b : slotBtns) b.setBounds (row1.removeFromLeft (juce::jmin (118, (row1.getWidth() - 200) / 8)).reduced (2, 4));
    row1.removeFromLeft (8);
    loadBtn.setBounds (row1.removeFromLeft (90).reduced (2, 4));
    dropBtn.setBounds (row1.removeFromLeft (90).reduced (2, 4));

    header.removeFromTop (4);
    auto row2 = header.removeFromTop (28);
    genreLbl.setBounds (row2.removeFromLeft (60));
    genreBox.setBounds (row2.removeFromLeft (190).reduced (2));
    focusLbl.setBounds (row2.removeFromLeft (80));
    focusBox.setBounds (row2.removeFromLeft (160).reduced (2));
    playLbl.setBounds (row2.removeFromLeft (130));
    playBox.setBounds (row2.removeFromLeft (130).reduced (2));
    row2.removeFromLeft (12);
    levelMatch.setBounds (row2.removeFromLeft (120));
    resetBtn.setBounds (row2.removeFromLeft (140).reduced (2));

    r.reduce (8, 8);
    auto left = r.removeFromLeft (r.getWidth() * 57 / 100);
    r.removeFromLeft (8);
    spectrum.setBounds (left.removeFromTop (left.getHeight() * 62 / 100));
    left.removeFromTop (8);
    correction.setBounds (left);

    auto top = r.removeFromTop (r.getHeight() * 46 / 100);
    stereo.setBounds (top.removeFromLeft (top.getWidth() / 2).withTrimmedRight (4));
    dynamics.setBounds (top.withTrimmedLeft (4));
    r.removeFromTop (8);
    recs.setBounds (r);
}

void MixIntelligenceEditor::timerCallback()
{
    auto v = proc.getView();
    spectrum.setView (v);
    stereo.setView (v);
    dynamics.setView (v);
    recs.setView (v);
    correction.setView (v);

    const bool monRef = proc.apvts.getRawParameterValue (params::monitor)->load() > 0.5f;
    mixBtn.setToggleState (! monRef, juce::dontSendNotification);
    refBtn.setToggleState (monRef, juce::dontSendNotification);

    auto& lib = proc.getLibrary();
    const int active = proc.getActiveSlot();
    for (int i = 0; i < ReferenceLibrary::kSlots; ++i)
    {
        const auto st = lib.getStatus (i);
        auto& b = slotBtns[(size_t) i];
        juce::String t = juce::String (i + 1);
        if (st.state == SlotStatus::Loading)    t << "  " << juce::String ((int) (st.progress * 100)) << "%";
        else if (st.state == SlotStatus::Ready) t << "  " << st.name.substring (0, 10);
        else if (st.state == SlotStatus::Error) t << "  error";
        b.setButtonText (t);
        b.setToggleState (i == active, juce::dontSendNotification);
        b.setTooltip (st.state == SlotStatus::Empty ? U ("Vacío: clic para cargar") : st.name + U (" — ") + st.message);
    }

    const auto st = lib.getStatus (active);
    juce::String s;
    if (st.state == SlotStatus::Empty) s = "Ref " + juce::String (active + 1) + U (": vacía (arrastra un archivo)");
    else s = "Ref " + juce::String (active + 1) + ": " + st.name + U ("  ·  ") + st.message;
    if (v && v->mix) s << U ("  ·  mezcla medida ") << juce::String (juce::roundToInt (v->mix->analysedSeconds)) << " s";
    if (s != statusText) { statusText = s; repaint (0, 0, getWidth(), kHeaderH); }
}

void MixIntelligenceEditor::chooseFile (int slot)
{
    chooser = std::make_unique<juce::FileChooser> ("Cargar referencia en el slot " + juce::String (slot + 1),
                                                   juce::File(), proc.getLibrary().wildcard());
    juce::Component::SafePointer<MixIntelligenceEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe, slot] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f.existsAsFile()) safe->proc.loadReference (slot, f);
                          });
}

void MixIntelligenceEditor::slotMenu (int slot)
{
    juce::PopupMenu m;
    m.addItem (1, "Cargar archivo...");
    m.addItem (2, "Quitar referencia", proc.getLibrary().getStatus (slot).state != SlotStatus::Empty);
    juce::Component::SafePointer<MixIntelligenceEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&slotBtns[(size_t) slot]), [safe, slot] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->chooseFile (slot);
        if (r == 2) safe->proc.clearReference (slot);
    });
}

int MixIntelligenceEditor::firstFreeSlot() const
{
    for (int i = 0; i < ReferenceLibrary::kSlots; ++i)
        if (proc.getLibrary().getStatus (i).state == SlotStatus::Empty) return i;
    return proc.getActiveSlot();
}

bool MixIntelligenceEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (proc.getLibrary().wildcard().containsIgnoreCase (juce::File (f).getFileExtension()))
        {
            dragHover = true; repaint();
            return true;
        }
    return false;
}

void MixIntelligenceEditor::fileDragExit (const juce::StringArray&)
{
    dragHover = false;
    repaint();
}

void MixIntelligenceEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    int slot = proc.getLibrary().getStatus (proc.getActiveSlot()).state == SlotStatus::Empty ? proc.getActiveSlot() : firstFreeSlot();
    for (const auto& f : files)
    {
        if (slot >= ReferenceLibrary::kSlots) break;
        proc.loadReference (slot, juce::File (f));
        slot = firstFreeSlot();
        if (proc.getLibrary().getStatus (slot).state != SlotStatus::Empty) break;
    }
    repaint();
}
