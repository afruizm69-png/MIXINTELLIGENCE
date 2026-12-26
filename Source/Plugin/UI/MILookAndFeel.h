#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace mi::ui
{
namespace col
{
    const juce::Colour bg        { 0xff111316 };
    const juce::Colour panel     { 0xff1a1d22 };
    const juce::Colour panelHi   { 0xff22262c };
    const juce::Colour edge      { 0xff2c3138 };
    const juce::Colour grid      { 0xff262a30 };
    const juce::Colour text      { 0xffdde2e8 };
    const juce::Colour dim       { 0xff7f8893 };
    const juce::Colour mix       { 0xff2ec5f5 };   // mezcla
    const juce::Colour ref       { 0xffff9f43 };   // referencia
    const juce::Colour ai        { 0xffb388ff };   // "inteligencia" / correcciones
    const juce::Colour good      { 0xff3ddc84 };
    const juce::Colour warn      { 0xffffc542 };
    const juce::Colour crit      { 0xffff5c5c };
}

/** Literales UTF-8 (acentos, símbolos) => juce::String */
inline juce::String U (const char* utf8) { return juce::String::fromUTF8 (utf8); }
inline juce::String U (const std::string& utf8) { return juce::String::fromUTF8 (utf8.c_str()); }

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Colour deltaColour (float absDelta, float tol)
{
    if (absDelta <= tol) return col::good;
    if (absDelta <= 2.5f * tol) return col::warn;
    return col::crit;
}

class MILookAndFeel : public juce::LookAndFeel_V4
{
public:
    MILookAndFeel()
    {
        setColourScheme ({ col::bg, col::panel, col::panelHi, col::dim, col::text, col::mix,
                           juce::Colours::black, col::mix, col::text });
        setColour (juce::TextButton::buttonColourId, col::panelHi);
        setColour (juce::TextButton::buttonOnColourId, col::mix.withAlpha (0.85f));
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        setColour (juce::ComboBox::backgroundColourId, col::panelHi);
        setColour (juce::ComboBox::outlineColourId, col::edge);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::PopupMenu::backgroundColourId, col::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::mix.withAlpha (0.3f));
        setColour (juce::TextEditor::backgroundColourId, col::bg);
        setColour (juce::TextEditor::outlineColourId, col::edge);
        setColour (juce::TextEditor::textColourId, col::text);
        setColour (juce::ListBox::backgroundColourId, col::bg);
        setColour (juce::Slider::thumbColourId, col::ai);
        setColour (juce::Slider::trackColourId, col::ai.withAlpha (0.6f));
        setColour (juce::Slider::rotarySliderFillColourId, col::ai);
        setColour (juce::Slider::rotarySliderOutlineColourId, col::edge);
        setColour (juce::Slider::textBoxTextColourId, col::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ToggleButton::textColourId, col::text);
        setColour (juce::ToggleButton::tickColourId, col::mix);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::ScrollBar::thumbColourId, col::edge);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgc;
        if (over) c = c.brighter (0.08f);
        if (down) c = c.darker (0.15f);
        g.setColour (c);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (14.0f, (float) h * 0.55f), true); }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearBarVertical)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
            return;
        }
        // Barra bipolar centrada en 0 dB
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f, 0.0f);
        g.setColour (col::bg);
        g.fillRoundedRectangle (r, 3.0f);
        const float zeroY = (float) s.getPositionOfValue (0.0);
        const auto c = s.findColour (juce::Slider::trackColourId);
        g.setColour (c);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (r.getX() + 1, std::min (zeroY, pos), r.getRight() - 1, std::max (zeroY, pos)));
        g.setColour (col::dim.withAlpha (0.6f));
        g.drawHorizontalLine ((int) zeroY, r.getX(), r.getRight());
        g.setColour (col::edge);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }
};

/** Panel base con título. */
class Panel : public juce::Component
{
public:
    explicit Panel (juce::String t) : title (std::move (t)) {}
    void paintPanel (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (col::dim);
        g.setFont (font (11.5f, true));
        g.drawText (title, 10, 6, getWidth() - 20, 16, juce::Justification::centredLeft);
    }
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (10).withTrimmedTop (16); }

protected:
    juce::String title;
};
} // namespace mi::ui
