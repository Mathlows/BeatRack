#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace br
{
namespace col
{
const juce::Colour bg       { 0xff0f1115 };
const juce::Colour panel    { 0xff181b22 };
const juce::Colour panel2   { 0xff20242d };
const juce::Colour line     { 0xff2c313c };
const juce::Colour text     { 0xffe2e8f0 };
const juce::Colour textDim  { 0xff8a93a5 };
} // namespace col

class BeatRackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BeatRackLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, col::bg);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::TextButton::buttonColourId, col::panel2);
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3b4252));
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, col::panel2);
        setColour (juce::ComboBox::outlineColourId, col::line);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::ComboBox::arrowColourId, col::textDim);
        setColour (juce::PopupMenu::backgroundColourId, col::panel);
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3b4252));
        setColour (juce::PopupMenu::headerTextColourId, col::textDim);
        setColour (juce::ToggleButton::textColourId, col::text);
        setColour (juce::ToggleButton::tickColourId, accent);
        setColour (juce::Slider::textBoxTextColourId, col::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    }

    juce::Colour accent { 0xff4fd1c5 };

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return juce::Font (juce::FontOptions (juce::jmin (13.0f, h * 0.55f))); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgc;
        if (over) c = c.brighter (0.08f);
        if (down) c = c.brighter (0.15f);
        g.setColour (c);
        g.fillRoundedRectangle (r, 4.0f);
        if (b.getToggleState())
        {
            g.setColour (accent);
            g.drawRoundedRectangle (r, 4.0f, 1.2f);
        }
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::textColourId, col::text);
        l->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::focusedOutlineColourId, accent);
        l->setColour (juce::TextEditor::backgroundColourId, col::panel2);
        l->setFont (juce::FontOptions (12.5f));
        return l;
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        g.setColour (on ? accent.withAlpha (0.25f) : col::panel2.brighter (over ? 0.06f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? accent : col::line);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (on ? juce::Colours::white : col::textDim);
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const float lw = 3.5f;

        juce::Path bgArc;
        bgArc.addCentredArc (centre.x, centre.y, radius - lw, radius - lw, 0.0f, a0, a1, true);
        g.setColour (col::line);
        g.strokePath (bgArc, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const auto fill = s.findColour (juce::Slider::rotarySliderFillColourId);
        juce::Path arc;
        // les paramètres bipolaires (pan, pitch) partent du centre
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        arc.addCentredArc (centre.x, centre.y, radius - lw, radius - lw, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
        g.setColour (fill);
        g.strokePath (arc, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (col::panel2);
        g.fillEllipse (juce::Rectangle<float> (radius * 1.2f, radius * 1.2f).withCentre (centre));
        juce::Path tick;
        tick.addRoundedRectangle (-1.5f, -(radius - lw * 2.2f), 3.0f, radius * 0.45f, 1.5f);
        g.setColour (col::text);
        g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (centre));
    }
};
} // namespace br
