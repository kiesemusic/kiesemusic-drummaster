// KieseMusic – GUI-Bausteine „Studio Glass“ (aus Vocal Push übernommen)
// Performance: keine Weichzeichner-Schatten in Komponenten, statische Flächen werden gecacht.
#pragma once
#include <JuceHeader.h>


namespace kmui
{
using namespace juce;

//==============================================================================
struct Theme
{
    Colour bg, glowA, glowB, card, cardBorder, cardNumber, text, dim, valueDim, track, well, wellBorder;
};
inline const Theme& darkTheme()
{
    static const Theme t { Colour (0xff0b0d12), Colour (0x2aea7321), Colour (0x22c40c0c), Colours::white.withAlpha (0.045f), Colours::white.withAlpha (0.10f),
                           Colours::white.withAlpha (0.05f), Colour (0xffeef0f4), Colour (0xff8a90a0), Colours::white.withAlpha (0.42f),
                           Colours::white.withAlpha (0.08f), Colours::white.withAlpha (0.04f), Colours::white.withAlpha (0.09f) };
    return t;
}
inline const Theme& lightTheme()
{
    static const Theme t { Colour (0xffeceef3), Colour (0x30ea7321), Colour (0x18c40c0c), Colours::white.withAlpha (0.70f), Colours::black.withAlpha (0.08f),
                           Colours::black.withAlpha (0.05f), Colour (0xff1d2028), Colour (0xff666b7a), Colours::black.withAlpha (0.45f),
                           Colours::black.withAlpha (0.10f), Colours::black.withAlpha (0.035f), Colours::black.withAlpha (0.08f) };
    return t;
}
inline bool& darkFlag() { static bool d = true; return d; }
inline int& themeVersion() { static int v = 0; return v; }
inline const Theme& th() { return darkFlag() ? darkTheme() : lightTheme(); }

namespace col
{
    const Colour gold    { 0xffffb435 };
    const Colour orange  { 0xffea7321 };
    const Colour red     { 0xffc40c0c };
    const Colour screen  { 0xff07080b };
    const Colour screen2 { 0xff11131a };
    const Colour sText   { 0xffeeeeee };
    const Colour sDim    { 0xff7c8090 };
}

inline Font font (float h, bool bold = true) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }

inline Colour brand (float t)
{
    t = jlimit (0.0f, 1.0f, t);
    return t < 0.5f ? col::gold.interpolatedWith (col::orange, t * 2.0f) : col::orange.interpolatedWith (col::red, (t - 0.5f) * 2.0f);
}

// Hintergrund mit warmem Marken-Glow (nur im Cache gezeichnet)
inline void drawBackground (Graphics& g, Rectangle<float> r)
{
    const auto& t = th();
    g.setColour (t.bg); g.fillRect (r);
    g.setGradientFill (ColourGradient (t.glowA, r.getWidth() * 0.15f, r.getHeight() * 0.1f, Colours::transparentBlack, r.getWidth() * 0.15f + 520, r.getHeight() * 0.1f, true));
    g.fillRect (r);
    g.setGradientFill (ColourGradient (t.glowB, r.getWidth() * 0.85f, r.getHeight() * 0.9f, Colours::transparentBlack, r.getWidth() * 0.85f + 560, r.getHeight() * 0.9f, true));
    g.fillRect (r);
}

// Glas-Kachel mit großer, blasser Nummer
inline void drawGlassCard (Graphics& g, Rectangle<float> r, const String& number, const String& title, float radius = 20.0f)
{
    const auto& t = th();
    if (! darkFlag())
    {
        g.setColour (Colours::black.withAlpha (0.05f));
        g.fillRoundedRectangle (r.translated (0, 3), radius);
    }
    g.setColour (t.card); g.fillRoundedRectangle (r, radius);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (darkFlag() ? 0.05f : 0.35f), r.getX(), r.getY(), Colours::transparentWhite, r.getX(), r.getY() + 90, false));
    g.fillRoundedRectangle (r.withHeight (90), radius);
    g.setColour (t.cardBorder); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    if (number.isNotEmpty())
    {
        g.setColour (t.cardNumber); g.setFont (font (44.0f));
        g.drawText (number, r.getX() + 16, r.getY() + 2, 90, 52, Justification::topLeft);
    }
    if (title.isNotEmpty())
    {
        g.setColour (t.dim); g.setFont (font (10.5f));
        g.drawText (title, r.getX() + 18, r.getY() + 14, r.getWidth() - 36, 14, Justification::centredLeft);
    }
}

// Unterbereich in einer Kachel (z. B. SATURATION / LOFI / DOUBLER)
inline void drawSubBox (Graphics& g, Rectangle<float> r, const String& title)
{
    const auto& t = th();
    g.setColour (t.well); g.fillRoundedRectangle (r, 14.0f);
    g.setColour (t.wellBorder); g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
    g.setColour (t.text); g.setFont (font (11.0f));
    g.drawText (title, r.getX() + 40, r.getY() + 10, r.getWidth() - 50, 16, Justification::centredLeft);
}

inline void drawSectionLabel (Graphics& g, Rectangle<float> r, const String& s)
{
    g.setColour (th().dim); g.setFont (font (12.0f));
    String spaced; for (auto c : s) { spaced << String::charToString (c) << " "; }
    g.drawText (spaced.trimEnd(), r, Justification::centred);
}

// Glas-Screen (dunkel in beiden Modi), ohne Schatten = schnell
inline void drawScreen (Graphics& g, Rectangle<float> r, float radius = 12.0f)
{
    g.setGradientFill (ColourGradient (col::screen2, r.getX(), r.getY(), col::screen, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

inline void drawPowerIcon (Graphics& g, Rectangle<float> r, bool on)
{
    const auto c = r.getCentre(); const float rad = r.getWidth() * 0.26f;
    Path arc; arc.addCentredArc (c.x, c.y, rad, rad, 0, 0.75f, MathConstants<float>::twoPi - 0.75f, true);
    g.setColour (on ? col::orange : th().dim);
    g.strokePath (arc, PathStrokeType (1.7f, PathStrokeType::curved, PathStrokeType::rounded));
    g.drawLine (c.x, c.y - rad - 1.5f, c.x, c.y - rad * 0.15f, 1.7f);
}

//==============================================================================
class LookAndFeel : public LookAndFeel_V4
{
public:
    LookAndFeel() { applyTheme(); }

    void applyTheme()
    {
        const auto& t = th();
        const Colour solid = darkFlag() ? Colour (0xff161a22) : Colour (0xfff7f8fb);
        setColour (Label::textColourId, t.text);
        setColour (ComboBox::backgroundColourId, solid);
        setColour (ComboBox::outlineColourId, t.cardBorder);
        setColour (ComboBox::textColourId, t.text);
        setColour (ComboBox::arrowColourId, col::orange);
        setColour (PopupMenu::backgroundColourId, solid);
        setColour (PopupMenu::textColourId, t.text);
        setColour (PopupMenu::headerTextColourId, col::orange);
        setColour (PopupMenu::highlightedBackgroundColourId, col::orange);
        setColour (PopupMenu::highlightedTextColourId, Colours::black);
        setColour (TextButton::textColourOffId, t.text);
        setColour (TextButton::textColourOnId, Colours::black);
        setColour (TooltipWindow::backgroundColourId, solid);
        setColour (TooltipWindow::textColourId, t.text);
        setColour (TooltipWindow::outlineColourId, t.cardBorder);
        setColour (TextEditor::backgroundColourId, solid);
        setColour (TextEditor::textColourId, t.text);
        setColour (Slider::textBoxTextColourId, t.text);
        setColour (Slider::textBoxBackgroundColourId, solid);
        setColour (Slider::textBoxOutlineColourId, t.cardBorder);
    }

    // Ring-Knob: dünne Bahn, Verlaufsbogen, leuchtender Punkt, Wert IM Knob
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        const auto& t = th();
        auto b = Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
        const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const bool active = s.isMouseOverOrDragging();
        const float strokeW = R > 60 ? 3.5f : 2.6f;

        Path track; track.addCentredArc (c.x, c.y, R, R, 0, a0, a1, true);
        g.setColour (t.track); g.strokePath (track, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));

        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        const float lo = jmin (from, ang), hi = jmax (from, ang);
        if (hi - lo > 0.005f)
        {
            Path arc; arc.addCentredArc (c.x, c.y, R, R, 0, lo, hi, true);
            const bool xtr = (bool) s.getProperties().getWithDefault ("extreme", false);   // EXTREME (PUSH 100 .. 200 %)
            g.setGradientFill (xtr ? ColourGradient (col::red, c.x - R, c.y + R, Colour (0xffff2d55), c.x + R, c.y - R, false)
                                   : ColourGradient (col::gold, c.x - R, c.y + R, col::red, c.x + R, c.y - R, false));
            g.strokePath (arc, PathStrokeType (strokeW, PathStrokeType::curved, PathStrokeType::rounded));
        }

        // innerer Glaskreis
        const float ir = R * 0.70f;
        g.setColour (darkFlag() ? Colours::white.withAlpha (active ? 0.07f : 0.035f) : Colours::white.withAlpha (active ? 0.95f : 0.75f));
        g.fillEllipse (c.x - ir, c.y - ir, ir * 2, ir * 2);
        g.setColour (t.cardBorder.withMultipliedAlpha (1.6f)); g.drawEllipse (c.x - ir, c.y - ir, ir * 2, ir * 2, 1.0f);

        // Punkt mit Glow
        const Point<float> d (c.x + std::sin (ang) * R, c.y - std::cos (ang) * R);
        const float dr = R > 60 ? 6.0f : 4.2f;
        g.setColour (col::orange.withAlpha (active ? 0.35f : 0.22f)); g.fillEllipse (d.x - dr * 2.1f, d.y - dr * 2.1f, dr * 4.2f, dr * 4.2f);
        g.setColour (darkFlag() ? Colours::white : Colour (0xff2a2d36)); g.fillEllipse (d.x - dr, d.y - dr, dr * 2, dr * 2);

        // Wert im Knob: dezent, beim Bewegen/Hover hervorgehoben
        const bool big = R > 60;
        auto text = s.getTextFromValue (s.getValue());
        g.setColour (big ? t.text : (active ? t.text : t.valueDim));
        g.setFont (font (big ? R * 0.30f : jmin (12.5f, ir * 0.42f), big || active));
        g.drawFittedText (text, Rectangle<float> (ir * 1.8f, ir * 1.1f).withCentre (c).toNearestInt(), Justification::centred, 2, 0.65f);
    }

    // Vertikaler Fader mit Glas-Griff
    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minP, float maxP, Slider::SliderStyle style, Slider& s) override
    {
        if (style == Slider::LinearHorizontal)
        {
            const auto& t = th();
            auto r = Rectangle<int> (x, y, w, h).toFloat();
            const float cy = r.getCentreY();
            g.setColour (t.track); g.fillRoundedRectangle (r.getX(), cy - 2.5f, r.getWidth(), 5.0f, 2.5f);
            g.setGradientFill (ColourGradient (col::gold, r.getX(), 0, col::red, r.getRight(), 0, false));
            g.fillRoundedRectangle (r.getX(), cy - 2.0f, pos - r.getX(), 4.0f, 2.0f);
            const float zeroX = r.getX() + r.getWidth() * (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum()));
            g.setColour (t.dim); g.fillRect (zeroX - 0.5f, cy - 6.0f, 1.0f, 12.0f);
            auto thumb = Rectangle<float> (14.0f, 20.0f).withCentre ({ pos, cy });
            g.setColour (Colours::black.withAlpha (0.25f)); g.fillRoundedRectangle (thumb.translated (0, 1.5f), 7.0f);
            g.setColour (darkFlag() ? Colours::white.withAlpha (0.92f) : Colours::white); g.fillRoundedRectangle (thumb, 7.0f);
            g.setColour (t.cardBorder); g.drawRoundedRectangle (thumb, 7.0f, 1.0f);
            g.setColour (s.isMouseOverOrDragging() ? col::red : col::orange); g.fillRoundedRectangle (thumb.reduced (6.0f, 6.0f), 1.0f);
            return;
        }
        if (style != Slider::LinearVertical) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minP, maxP, style, s); return; }
        const auto& t = th();
        auto r = Rectangle<int> (x, y, w, h).toFloat();
        const float cx = r.getCentreX();
        g.setColour (t.track); g.fillRoundedRectangle (cx - 2.5f, r.getY(), 5.0f, r.getHeight(), 2.5f);
        g.setGradientFill (ColourGradient (col::red, 0, r.getY(), col::gold, 0, r.getBottom(), false));
        g.fillRoundedRectangle (cx - 2.0f, pos, 4.0f, r.getBottom() - pos, 2.0f);
        for (int i = 0; i <= 10; ++i)
        {
            const float yy = r.getY() + r.getHeight() * i / 10.0f;
            g.setColour (t.track);
            g.fillRect (cx - 14.0f, yy, i % 5 == 0 ? 6.0f : 4.0f, 1.0f);
            g.fillRect (cx + 9.0f, yy, i % 5 == 0 ? 6.0f : 4.0f, 1.0f);
        }
        auto thumb = Rectangle<float> (30.0f, 14.0f).withCentre ({ cx, pos });
        g.setColour (Colours::black.withAlpha (0.25f)); g.fillRoundedRectangle (thumb.translated (0, 2), 7.0f);
        g.setColour (darkFlag() ? Colours::white.withAlpha (0.92f) : Colours::white); g.fillRoundedRectangle (thumb, 7.0f);
        g.setColour (t.cardBorder); g.drawRoundedRectangle (thumb, 7.0f, 1.0f);
        g.setColour (s.isMouseOverOrDragging() ? col::red : col::orange); g.fillRoundedRectangle (thumb.reduced (7.0f, 6.0f), 1.0f);
    }

    void drawToggleButton (Graphics& g, ToggleButton& b, bool hi, bool) override
    {
        const auto& t = th();
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        if (on) { g.setGradientFill (ColourGradient (col::gold, r.getX(), r.getY(), col::orange, r.getRight(), r.getBottom(), false)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
        else    { g.setColour (t.well); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
        g.setColour (on ? col::gold : (hi ? col::orange : t.wellBorder)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        g.setColour (on ? Colours::black : t.text); g.setFont (font (jmin (11.0f, r.getHeight() * 0.5f)));
        g.drawText (b.getButtonText(), r, Justification::centred);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool hi, bool down) override
    {
        const auto& t = th();
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        if (down || on) { g.setGradientFill (ColourGradient (col::gold, r.getX(), r.getY(), col::orange, r.getRight(), r.getBottom(), false)); }
        else g.setColour (t.well);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (hi ? col::orange : t.wellBorder); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
    }
    void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
    {
        g.setColour (b.getToggleState() ? Colours::black : th().text);
        g.setFont (font (11.0f));
        g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedRight ((int) b.getProperties().getWithDefault ("iconPad", 0)), Justification::centred);
    }

    void drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& cb) override
    {
        const auto& t = th();
        auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (t.well); g.fillRoundedRectangle (r, h * 0.5f);
        g.setColour (cb.hasKeyboardFocus (false) ? col::orange : t.wellBorder); g.drawRoundedRectangle (r, h * 0.5f, 1.0f);
        Path arrow; const float ax = (float) w - 14.0f, ay = h * 0.5f;
        arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (cb.isEnabled() ? col::orange : t.dim); g.fillPath (arrow);
    }
    Font getComboBoxFont (ComboBox&) override { return font (12.0f); }
    Font getPopupMenuFont() override { return font (14.0f, false); }
    void positionComboBoxText (ComboBox& cb, Label& l) override
    {
        l.setBounds (10, 1, cb.getWidth() - 28, cb.getHeight() - 2);
        l.setFont (getComboBoxFont (cb));
        l.setJustificationType (Justification::centred);
    }
};

//==============================================================================
// Knob: Wert im Ring, Name darunter (Doppelklick = Standardwert, Rechtsklick/Strg = Eingabe)
class Knob : public Component
{
public:
    Knob (AudioProcessorValueTreeState& s, const String& paramId, const String& title, float titleSize = 10.5f)
        : name (title), tsize (titleSize)
    {
        slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (MathConstants<float>::pi * 1.22f, MathConstants<float>::pi * 2.78f, true);
        slider.setMouseDragSensitivity (220);
        slider.setRepaintsOnMouseActivity (true);
        auto* p = s.getParameter (paramId);
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, paramId, slider);
    }
    void setTooltip (const String& t) { slider.setTooltip (t); }
    void paint (Graphics& g) override
    {
        g.setColour (th().text.withAlpha (0.9f)); g.setFont (font (tsize));
        g.drawText (name, getLocalBounds().removeFromBottom ((int) tsize + 4), Justification::centred);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom ((int) tsize + 2)); }
    Slider slider;
private:
    String name; float tsize;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

// Vertikaler Fader mit Wert-Pille und Titel
class Fader : public Component
{
public:
    Fader (AudioProcessorValueTreeState& s, const String& paramId, const String& title) : name (title)
    {
        slider.setSliderStyle (Slider::LinearVertical);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        auto* p = s.getParameter (paramId);
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, paramId, slider);
        slider.onValueChange = [this] { repaint (getLocalBounds().removeFromTop (20)); };
    }
    void setTooltip (const String& t) { slider.setTooltip (t); }
    void paint (Graphics& g) override
    {
        const auto& t = th();
        auto r = getLocalBounds().toFloat();
        auto pill = r.removeFromTop (18).withSizeKeepingCentre (jmin (r.getWidth(), 54.0f), 16.0f);
        g.setColour (t.well); g.fillRoundedRectangle (pill, 8.0f);
        g.setColour (t.wellBorder); g.drawRoundedRectangle (pill, 8.0f, 1.0f);
        g.setColour (t.text); g.setFont (font (10.0f));
        g.drawText (slider.getTextFromValue (slider.getValue()), pill, Justification::centred);
        g.setColour (t.text.withAlpha (0.9f)); g.setFont (font (9.5f));
        g.drawFittedText (name, r.removeFromBottom (26).toNearestInt(), Justification::centred, 2, 0.8f);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (24).withTrimmedBottom (28)); }
    Slider slider;
private:
    String name;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

// Horizontaler Fader mit Titel links und gut lesbarem Wert rechts (z. B. OUTPUT im Header)
class HFader : public Component
{
public:
    HFader (AudioProcessorValueTreeState& s, const String& paramId, const String& title) : name (title)
    {
        slider.setSliderStyle (Slider::LinearHorizontal);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setRepaintsOnMouseActivity (true);
        auto* p = s.getParameter (paramId);
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, paramId, slider);
        slider.onValueChange = [this] { repaint(); };
    }
    void setTooltip (const String& t) { slider.setTooltip (t); }
    void paint (Graphics& g) override
    {
        const auto& t = th();
        auto r = getLocalBounds().toFloat();
        g.setColour (t.well); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (t.wellBorder); g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f);
        g.setColour (t.dim); g.setFont (font (10.5f));
        g.drawText (name, r.withWidth (64).withTrimmedLeft (12), Justification::centredLeft);
        g.setColour (t.text); g.setFont (font (12.0f));
        g.drawText (slider.getTextFromValue (slider.getValue()), r.withLeft (r.getRight() - 72).withTrimmedRight (12), Justification::centredRight);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedLeft (66).withTrimmedRight (74)); }
    Slider slider;
private:
    String name;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

// Kompakter Regler: Titel + Wert oben, Schieber darunter (für Karten mit mehreren Parametern)
class MiniSlider : public Component
{
public:
    MiniSlider (AudioProcessorValueTreeState& s, const String& paramId, const String& title) : name (title)
    {
        slider.setSliderStyle (Slider::LinearHorizontal);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        auto* p = s.getParameter (paramId);
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
        addAndMakeVisible (slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, paramId, slider);
        slider.onValueChange = [this] { repaint(); if (onChange) onChange(); };
    }
    std::function<String (double)> valueText;       // optional: eigene Anzeige (z. B. abhängig von anderen Reglern)
    std::function<void()> onChange;
    void setTooltip (const String& t) { slider.setTooltip (t); }
    void paint (Graphics& g) override
    {
        const auto& t = th();
        auto top = getLocalBounds().removeFromTop (13).toFloat();
        g.setColour (t.dim); g.setFont (font (9.0f));
        g.drawText (name, top, Justification::centredLeft);
        g.setColour (t.text); g.setFont (font (10.0f));
        g.drawText (valueText ? valueText (slider.getValue()) : slider.getTextFromValue (slider.getValue()), top, Justification::centredRight);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (12)); }
    Slider slider;
private:
    String name;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

class PowerButton : public Button
{
public:
    PowerButton (AudioProcessorValueTreeState& s, const String& paramId) : Button ("power")
    {
        setClickingTogglesState (true);
        att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, paramId, *this);
        setTitle ("An/Aus");
    }
    void paintButton (Graphics& g, bool hi, bool) override
    {
        const auto& t = th();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        if ((bool) getProperties().getWithDefault ("onActive", false))
        {
            // sitzt auf einem aktiven (goldenen) Seiten-Button: dunkel hinterlegt + schwarzer Rand, Farben bleiben
            g.setColour (Colour (0xff17130f)); g.fillEllipse (r);
            g.setColour (hi ? col::orange : Colours::black); g.drawEllipse (r, 1.5f);
            drawPowerIcon (g, r.reduced (0.5f), getToggleState());
            return;
        }
        g.setColour (getToggleState() ? col::orange.withAlpha (0.16f) : t.well); g.fillEllipse (r);
        g.setColour (hi ? col::orange : t.wellBorder); g.drawEllipse (r, 1.0f);
        drawPowerIcon (g, r, getToggleState());
    }
private:
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> att;
};

class Toggle : public ToggleButton
{
public:
    Toggle (AudioProcessorValueTreeState& s, const String& paramId, const String& text) : ToggleButton (text)
    { att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, paramId, *this); }
private:
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> att;
};

class Choice : public ComboBox
{
public:
    Choice (AudioProcessorValueTreeState& s, const String& paramId, const StringArray& items)
    { addItemList (items, 1); att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, paramId, *this); }
private:
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

//==============================================================================
// Anklickbare Typ-Kacheln (alle auf einen Blick)
class TileSelector : public Component
{
public:
    TileSelector (AudioProcessorValueTreeState& s, const String& paramId, const StringArray& labels, int columns)
        : names (labels), cols (columns)
    {
        att = std::make_unique<ParameterAttachment> (*s.getParameter (paramId), [this] (float v) { current = roundToInt (v); repaint(); }, nullptr);
        att->sendInitialUpdate();
    }
    void paint (Graphics& g) override
    {
        const auto& t = th();
        for (int i = 0; i < names.size(); ++i)
        {
            auto r = cell (i).reduced (2.0f);
            const bool on = i == current;
            if (on) { g.setGradientFill (ColourGradient (col::gold, r.getX(), r.getY(), col::orange, r.getRight(), r.getBottom(), false)); g.fillRoundedRectangle (r, 8.0f); }
            else
            {
                g.setColour (t.well); g.fillRoundedRectangle (r, 8.0f);
                g.setColour (i == hover ? col::orange : t.wellBorder); g.drawRoundedRectangle (r, 8.0f, 1.0f);
            }
            g.setColour (on ? Colours::black : t.text); g.setFont (font (9.5f));
            g.drawFittedText (names[i], r.toNearestInt().reduced (2, 0), Justification::centred, 1, 0.7f);
        }
    }
    void mouseMove (const MouseEvent& e) override { const int h = indexAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const MouseEvent&) override   { hover = -1; repaint(); }
    void mouseUp (const MouseEvent& e) override   { const int i = indexAt (e.position); if (i >= 0) att->setValueAsCompleteGesture ((float) i); }
private:
    Rectangle<float> cell (int i) const
    {
        const int rows = (names.size() + cols - 1) / cols;
        const float w = (float) getWidth() / cols, h = (float) getHeight() / rows;
        return { (i % cols) * w, (i / cols) * h, w, h };
    }
    int indexAt (Point<float> p) const { for (int i = 0; i < names.size(); ++i) if (cell (i).contains (p)) return i; return -1; }
    StringArray names; int cols = 3, current = 0, hover = -1;
    std::unique_ptr<ParameterAttachment> att;
};

// Screen mit Typ-Karussell (< NAME >)
class CarouselScreen : public Component
{
public:
    std::function<void (Graphics&, Rectangle<float>, int)> drawVisual;
    CarouselScreen (AudioProcessorValueTreeState& s, const String& paramId, const StringArray& labels) : names (labels)
    {
        att = std::make_unique<ParameterAttachment> (*s.getParameter (paramId), [this] (float v) { current = roundToInt (v); repaint(); }, nullptr);
        att->sendInitialUpdate();
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        drawScreen (g, r);
        auto inner = r.reduced (24, 6);
        auto bottom = inner.removeFromBottom (22);
        if (drawVisual) { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (inner.toNearestInt()); drawVisual (g, inner, current); }
        g.setColour (col::sText); g.setFont (font (10.5f));
        g.drawText (names[current], bottom.removeFromTop (13), Justification::centred);
        const int n = names.size();
        float dx = bottom.getCentreX() - (n * 8.0f) * 0.5f;
        for (int i = 0; i < n; ++i, dx += 8.0f)
        {
            g.setColour (i == current ? col::orange : col::sDim.withAlpha (0.55f));
            const float dd = i == current ? 5.0f : 3.5f;
            g.fillEllipse (dx + (5.0f - dd) * 0.5f, bottom.getCentreY() - dd * 0.5f, dd, dd);
        }
        g.setFont (font (16.0f));
        g.setColour (hoverSide < 0 ? col::orange : col::sDim);
        g.drawText ("<", r.withWidth (24).withTrimmedBottom (18), Justification::centred);
        g.setColour (hoverSide > 0 ? col::orange : col::sDim);
        g.drawText (">", r.withLeft (r.getRight() - 24).withTrimmedBottom (18), Justification::centred);
    }
    void mouseMove (const MouseEvent& e) override { const int s = side (e.x); if (s != hoverSide) { hoverSide = s; repaint(); } }
    void mouseExit (const MouseEvent&) override   { hoverSide = 0; repaint(); }
    void mouseUp (const MouseEvent& e) override
    {
        const int s = side (e.x); if (s == 0) return;
        const int n = names.size();
        att->setValueAsCompleteGesture ((float) ((current + s + n) % n));
    }
private:
    int side (int x) const { return x < 30 ? -1 : (x > getWidth() - 30 ? 1 : 0); }
    StringArray names; int current = 0, hoverSide = 0;
    std::unique_ptr<ParameterAttachment> att;
};

class VisualScreen : public Component
{
public:
    explicit VisualScreen (const String& t) : title (t) { setOpaque (false); }
    std::function<void (Graphics&, Rectangle<float>)> drawVisual;
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        drawScreen (g, r);
        auto inner = r.reduced (8, 6);
        if (title.isNotEmpty())
        {
            auto label = inner.removeFromBottom (13);
            g.setColour (col::sText); g.setFont (font (10.0f));
            g.drawText (title, label, Justification::centred);
        }
        if (drawVisual) { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (inner.toNearestInt()); drawVisual (g, inner); }
    }
private:
    String title;
};

class Segments : public Component, public SettableTooltipClient
{
public:
    Segments (AudioProcessorValueTreeState& s, const String& paramId, const StringArray& labels) : names (labels)
    {
        att = std::make_unique<ParameterAttachment> (*s.getParameter (paramId), [this] (float v) { current = roundToInt (v); repaint(); }, nullptr);
        att->sendInitialUpdate();
    }
    void paint (Graphics& g) override
    {
        const auto& t = th();
        const float w = (float) getWidth() / (float) names.size();
        for (int i = 0; i < names.size(); ++i)
        {
            auto r = Rectangle<float> (i * w, 0, w, (float) getHeight()).reduced (2.0f, 1.0f);
            const bool on = i == current;
            if (on) { g.setGradientFill (ColourGradient (col::gold, r.getX(), r.getY(), col::orange, r.getRight(), r.getBottom(), false)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
            else    { g.setColour (t.well); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); g.setColour (t.wellBorder); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f); }
            g.setColour (on ? Colours::black : t.text); g.setFont (font (10.5f));
            g.drawFittedText (names[i], r.toNearestInt(), Justification::centred, 1, 0.62f);
        }
    }
    void mouseUp (const MouseEvent& e) override
    { att->setValueAsCompleteGesture ((float) jlimit (0, names.size() - 1, (int) (e.x / ((float) getWidth() / (float) names.size())))); }
private:
    StringArray names; int current = 0;
    std::unique_ptr<ParameterAttachment> att;
};

//==============================================================================
inline void drawBar (Graphics& g, Rectangle<float> r, float t)
{
    g.setColour (Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setGradientFill (ColourGradient (col::gold, r.getX(), 0, col::red, r.getRight(), 0, false));
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.0f, 1.0f, t)), r.getHeight() * 0.5f);
}
inline void screenText (Graphics& g, Rectangle<float> r, const String& s, Justification j, float size = 9.5f, Colour c = col::sDim)
{
    g.setColour (c); g.setFont (font (size, false)); g.drawText (s, r, j);
}

// Hilfsklasse: gecachter, statischer Hintergrund einer Seite
class BackgroundCache
{
public:
    template <typename Fn>
    void draw (Graphics& g, Component& c, Fn&& renderStatic)
    {
        const float scale = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const int w = roundToInt (c.getWidth() * scale), h = roundToInt (c.getHeight() * scale);
        if (img.isNull() || img.getWidth() != w || img.getHeight() != h || version != themeVersion())
        {
            img = Image (Image::ARGB, jmax (1, w), jmax (1, h), true);
            Graphics ig (img);
            ig.addTransform (AffineTransform::scale (scale));
            renderStatic (ig);
            version = themeVersion();
        }
        g.drawImage (img, c.getLocalBounds().toFloat());
    }
    void invalidate() { img = {}; }
private:
    Image img;
    int version = -1;
};

} // namespace kmui
