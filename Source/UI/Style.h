#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace br
{

// Majuscules, accents compris (toUpperCase dépend de la locale)
inline juce::String upperText (const juce::String& t)
{
    auto u = t.toUpperCase();
    const juce::juce_wchar lo[] = { 0xe0, 0xe2, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xee, 0xef, 0xf4, 0xf9, 0xfb };
    for (auto c : lo) u = u.replaceCharacter (c, (juce::juce_wchar) (c - 0x20));
    return u;
}

// Thème "noir contrasté" : gris très sombres, orange pour l'interface, couleur propre à chaque effet sur ses courbes.
namespace col
{
const juce::Colour bg        { 0xff111214 };   // fond
const juce::Colour header    { 0xff18191c };   // barre du haut, en-têtes de section
const juce::Colour panel     { 0xff1c1d21 };   // panneaux
const juce::Colour panel2    { 0xff26282d };   // boutons, onglet sélectionné
const juce::Colour display   { 0xff0c0d0f };   // zone de courbe, listes, champs
const juce::Colour line      { 0xff2c2e34 };   // grilles, arcs vides
const juce::Colour text      { 0xffeeeef0 };
const juce::Colour textDim   { 0xff7d8089 };
const juce::Colour accent    { 0xffff8c1a };   // orange
const juce::Colour accent2   { 0xffffc24a };   // ambre : tête de lecture, infos
const juce::Colour knobBody  { 0xff16171a };
const juce::Colour pill      { 0xff1a1b1f };   // pastilles de nom sous les réglages
const juce::Colour selected  { 0xff2d2a26 };   // fond d'un bouton actif
} // namespace col

class BeatRackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BeatRackLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, col::bg);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::TextButton::buttonColourId, col::panel2);
        setColour (juce::TextButton::buttonOnColourId, col::selected);
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, col::accent);
        setColour (juce::ComboBox::backgroundColourId, col::display);
        setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::ComboBox::arrowColourId, col::textDim);
        setColour (juce::PopupMenu::backgroundColourId, col::panel);
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::selected);
        setColour (juce::PopupMenu::highlightedTextColourId, col::accent);
        setColour (juce::PopupMenu::headerTextColourId, col::textDim);
        setColour (juce::ToggleButton::textColourId, col::text);
        setColour (juce::ToggleButton::tickColourId, col::accent);
        setColour (juce::Slider::textBoxTextColourId, col::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::rotarySliderFillColourId, col::accent);
        setColour (juce::AlertWindow::backgroundColourId, col::panel);
        setColour (juce::AlertWindow::textColourId, col::text);
        setColour (juce::AlertWindow::outlineColourId, col::line);
        setColour (juce::TextEditor::backgroundColourId, col::display);
        setColour (juce::TextEditor::textColourId, col::text);
        setColour (juce::TextEditor::outlineColourId, col::line);
        setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
        setColour (juce::TextEditor::highlightColourId, col::accent.withAlpha (0.35f));
        setColour (juce::CaretComponent::caretColourId, col::accent);
        setColour (juce::TooltipWindow::backgroundColourId, col::panel2);
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::line);
        setColour (juce::ScrollBar::thumbColourId, col::line);
    }

    // Texte des boutons en majuscules, sauf ceux marqués "keepCase" (noms de presets)
    static bool upper (const juce::Component& c) { return ! (bool) c.getProperties().getWithDefault ("keepCase", false); }

    juce::Font getTextButtonFont (juce::TextButton& b, int h) override
    {
        return juce::Font (juce::FontOptions (juce::jmin (upper (b) ? 12.0f : 13.5f, h * 0.55f), b.getToggleState() ? juce::Font::bold : juce::Font::plain))
            .withExtraKerningFactor (upper (b) ? 0.04f : 0.0f);
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
    juce::Font getAlertWindowMessageFont() override { return juce::Font (juce::FontOptions (14.0f)); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgc;
        if (! b.isEnabled()) c = c.withMultipliedAlpha (0.5f);
        if (over) c = c.brighter (0.08f);
        if (down) c = c.brighter (0.15f);
        g.setColour (c);
        g.fillRoundedRectangle (r, 4.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        auto c = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        g.setColour (b.isEnabled() ? c : c.withMultipliedAlpha (0.4f));
        auto t = b.getButtonText();
        if (upper (b)) t = upperText (t);
        g.drawFittedText (t, b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.8f);
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::textColourId, col::text);
        l->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
        l->setColour (juce::TextEditor::backgroundColourId, col::display);
        l->setFont (juce::FontOptions (12.0f));
        return l;
    }

    // Bascule = bouton plat ; actif : fond chaud et texte orange
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        g.setColour ((on ? col::selected : col::panel2).brighter (over ? 0.08f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? col::accent : col::text.withAlpha (0.85f));
        g.setFont (juce::Font (juce::FontOptions (11.5f, on ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (0.04f));
        g.drawFittedText (upperText (b.getButtonText()), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.8f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId).brighter (box.isMouseOver (true) ? 0.06f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        juce::Path p;
        const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
        p.startNewSubPath (cx - 4.0f, cy - 2.0f);
        p.lineTo (cx, cy + 2.0f);
        p.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (col::textDim);
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 0, box.getWidth() - 26, box.getHeight());
        label.setFont (getComboBoxFont (box));
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (col::panel);
        g.setColour (col::line);
        g.drawRect (0, 0, w, h);
    }

    // Potard façon Vital : anneau orange autour d'un corps sombre, aiguille claire
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const float lw = juce::jmax (3.0f, radius * 0.13f);
        const float ringR = radius - lw * 0.5f;

        juce::Path bgArc;
        bgArc.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, a0, a1, true);
        g.setColour (col::line);
        g.strokePath (bgArc, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;   // pan, pitch : depuis le centre
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        if (std::abs (ang - from) > 0.01f)
        {
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
            g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
            g.strokePath (arc, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float bodyR = radius - lw - 3.0f;
        g.setColour (col::knobBody);
        g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

        const auto dir = juce::Point<float> (std::sin (ang), -std::cos (ang));
        g.setColour (col::text);
        g.drawLine ({ centre + dir * (bodyR * 0.25f), centre + dir * (bodyR - 2.0f) }, 2.4f);
    }
};

// Pastille de nom sous un réglage (style Vital)
inline void drawPill (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (col::pill);
    g.fillRoundedRectangle (r, 4.0f);
}
} // namespace br
