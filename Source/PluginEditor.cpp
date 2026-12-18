// KieseMusic Drummaster – Oberfläche (KieseMusic-Look wie Vocal Push)
#include "PluginEditor.h"
#if KM_HAS_LOGO
 #include "BinaryData.h"
#endif

using namespace juce;
using namespace kmui;

static const Image& kmLogo()
{
    static Image img = []
    {
       #if KM_HAS_LOGO
        return ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
       #else
        return Image();
       #endif
    }();
    return img;
}

//==============================================================================
// Layout (Koordinaten im 1000 x 700-Raster, das Fenster wird stufenlos skaliert)
namespace lay
{
    const Rectangle<float> stemCard  { 16, 76, 968, 160 };
    const Rectangle<float> sumCard   { 16, 248, 968, 418 };
    const Rectangle<float> secTone   { 30, 282, 236, 176 };
    const Rectangle<float> secLow    { 30, 468, 236, 184 };
    const Rectangle<float> secPunch  { 278, 282, 318, 370 };
    const Rectangle<float> secGlue   { 608, 282, 176, 266 };
    const Rectangle<float> secLimit  { 608, 558, 176, 94 };
    const Rectangle<float> secPar    { 796, 282, 174, 166 };
    const Rectangle<float> secSmash  { 796, 458, 174, 194 };
}

static void drawSection (Graphics& g, Rectangle<float> r, const String& title)
{
    const auto& t = th();
    g.setColour (t.well); g.fillRoundedRectangle (r, 14.0f);
    g.setColour (t.wellBorder); g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
    g.setColour (t.text); g.setFont (font (11.0f));
    g.drawText (title, r.getX() + 14, r.getY() + 9, r.getWidth() - 28, 16, Justification::centredLeft);
}

static void drawHeader (Graphics& g, const Image& logo, int width, int height)
{
    const auto& t = th();
    if (logo.isValid()) g.drawImage (logo, Rectangle<float> (18, 8, 104, 52), RectanglePlacement::xLeft | RectanglePlacement::yMid);
    GlyphArrangement ga; ga.addLineOfText (font (24.0f), "DRUMMASTER", 0, 0);
    Path title; ga.createPath (title);
    auto tb = title.getBounds();
    title.applyTransform (AffineTransform::translation (136 - tb.getX(), 30 - tb.getCentreY()));
    tb = title.getBounds();
    g.setGradientFill (ColourGradient (col::gold, tb.getX(), 0, col::red, tb.getRight(), 0, false));
    g.fillPath (title);
    g.setColour (t.dim); g.setFont (font (9.0f));
    g.drawText (String::fromUTF8 ("\xe2\x98\x86 DRUM BUS \xe2\x98\x86"), Rectangle<float> (tb.getX(), tb.getBottom() + 4, tb.getWidth(), 11), Justification::centred);
    g.setColour (t.dim.withAlpha (0.8f)); g.setFont (font (9.5f, false));
    g.drawText ("kiesemusic.de", Rectangle<int> (18, height - 30, width - 36, 26), Justification::centredRight);
    g.drawText ("KieseMusic Drummaster v0.1 (Phase 1)", Rectangle<int> (18, height - 30, width - 36, 26), Justification::centredLeft);
}

//==============================================================================
void DMMeters::setValues (float glue, float smash, float lim, float ag, float inPk, float outPk)
{
    g = jmax (glue, g * 0.85f); s = jmax (smash, s * 0.85f); l = jmax (lim, l * 0.85f); a = ag;
    in  = jmax (Decibels::gainToDecibels (inPk, -60.0f), in - 1.5f);
    out = jmax (Decibels::gainToDecibels (outPk, -60.0f), out - 1.5f);
    repaint();
}

static String grText (float v) { return v < 0.05f ? String ("0.0 dB") : "-" + String (v, 1) + " dB"; }

void DMMeters::paint (Graphics& gr)
{
    auto r = getLocalBounds().toFloat();
    drawScreen (gr, r, 10.0f);
    auto inner = r.reduced (12, 8);
    const float rowH = inner.getHeight() / 3.0f;

    auto bar = [&] (Rectangle<float> row, const String& name, float value, float maxV, const String& text)
    {
        screenText (gr, row.removeFromLeft (52), name, Justification::centredLeft, 9.5f, col::sText);
        screenText (gr, row.removeFromRight (58), text, Justification::centredRight, 9.5f, col::sText);
        drawBar (gr, row.reduced (4, row.getHeight() * 0.5f - 3.0f), value / maxV);
    };
    auto left = inner.withWidth (inner.getWidth() * 0.5f - 6.0f);
    auto right = inner.withLeft (left.getRight() + 12.0f);

    bar (left.withHeight (rowH),                       "GLUE",  g, 24.0f, grText (g));
    bar (left.withHeight (rowH).translated (0, rowH),  "SMASH", s, 40.0f, grText (s));
    bar (left.withHeight (rowH).translated (0, rowH * 2), "LIMIT", l, 12.0f, grText (l));
    bar (right.withHeight (rowH),                      "IN",    in + 60.0f, 60.0f, String (in, 1) + " dB");
    bar (right.withHeight (rowH).translated (0, rowH), "OUT",   out + 60.0f, 60.0f, String (out, 1) + " dB");
    screenText (gr, right.withHeight (rowH).translated (0, rowH * 2), "AUTO-GAIN  " + String (a >= 0 ? "+" : "") + String (a, 1) + " dB",
                Justification::centredLeft, 9.5f, col::sText);
}

//==============================================================================
void DMStemRow::paint (Graphics& g)
{
    const auto& t = th();
    static const char* names[] = { "KICK", "SNARE", "TOMS", "HIHAT", "OVERHEADS", "ROOM" };
    const float w = getWidth() / 6.0f;
    for (int i = 0; i < 6; ++i)
    {
        auto r = Rectangle<float> (i * w, 0, w, (float) getHeight()).reduced (6, 2);
        g.setColour (t.well); g.fillRoundedRectangle (r, 12.0f);
        g.setColour (t.wellBorder); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
        g.setColour (t.dim.withAlpha (0.5f)); g.fillEllipse (r.getX() + 14, r.getY() + 14, 9, 9);   // Hit-LED (aus)
        g.setColour (t.text.withAlpha (0.55f)); g.setFont (font (11.0f));
        g.drawText (names[i], r.withTrimmedTop (8).withHeight (20), Justification::centred);
        g.setColour (t.track);
        g.fillRoundedRectangle (r.getCentreX() - 2.0f, r.getY() + 40, 4.0f, r.getHeight() - 56, 2.0f);
    }
    // Hinweis über der Reihe
    auto label = getLocalBounds().toFloat().withSizeKeepingCentre (360, 30);
    g.setColour (darkFlag() ? Colour (0xee11131a) : Colour (0xeef7f8fb)); g.fillRoundedRectangle (label, 15.0f);
    g.setColour (col::orange); g.drawRoundedRectangle (label, 15.0f, 1.0f);
    g.setColour (t.text); g.setFont (font (11.0f));
    g.drawText (String::fromUTF8 ("STEM-ERKENNUNG FOLGT IN PHASE 2"), label, Justification::centred);
}

//==============================================================================
DMContent::DMContent (KMDrummasterProcessor& p)
    : proc (p),
      autoGain (p.apvts, dmid::autoGain, "AUTO-GAIN"),
      tone (p.apvts, dmid::tone, "TONE"), sub (p.apvts, dmid::sub, "SUB"), tight (p.apvts, dmid::tight, "TIGHT"),
      punch (p.apvts, dmid::punch, "PUNCH", 14.0f), glue (p.apvts, dmid::glue, "AMOUNT"),
      parDrive (p.apvts, dmid::parDrive, "DRIVE"), parMix (p.apvts, dmid::parMix, "MIX"), smash (p.apvts, dmid::smash, "SMASH", 12.0f),
      lowShelf (p.apvts, dmid::lowShelf, "LOW 90 Hz"), highShelf (p.apvts, dmid::highShelf, "HIGH 10 kHz"), lowFreq (p.apvts, dmid::lowFreq, "FREQ"),
      glueAtt (p.apvts, dmid::glueAtt, "ATTACK"), glueRel (p.apvts, dmid::glueRel, "RELEASE"), glueScHp (p.apvts, dmid::glueScHp, "SC HIGHPASS"),
      ceiling (p.apvts, dmid::ceiling, "CEILING"), output (p.apvts, dmid::output, "OUTPUT"),
      glueRatio (p.apvts, dmid::glueRatio, { "2:1", "4:1", "10:1" }),
      limiterOn (p.apvts, dmid::limiter, "ON")
{
    logo = kmLogo();

    for (auto& pr : dm::factoryPresets()) presetBox.addItem (pr.name, presetBox.getNumItems() + 1);
    presetBox.setSelectedId (proc.currentPreset + 1, dontSendNotification);
    presetBox.setTooltip (String::fromUTF8 ("Werks-Presets: Neutral (alles aus), Rock, Metal, Pop"));
    presetBox.onChange = [this] { proc.applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    btnA.setClickingTogglesState (false); btnB.setClickingTogglesState (false);
    btnA.onClick = [this] { proc.switchSlot (0); refreshTopBar(); };
    btnB.onClick = [this] { proc.switchSlot (1); refreshTopBar(); };
    btnCopy.onClick = [this] { proc.copyToOtherSlot(); };
    btnA.setTooltip (String::fromUTF8 ("Einstellung A")); btnB.setTooltip (String::fromUTF8 ("Einstellung B"));
    btnCopy.setTooltip (String::fromUTF8 ("Aktuelle Einstellung in den anderen Slot kopieren"));
    for (auto* b : { &btnA, &btnB, &btnCopy }) addAndMakeVisible (*b);
    autoGain.setTooltip (String::fromUTF8 ("Hält die Lautheit gleich, egal wie stark du bearbeitest – so hörst du, ob es wirklich besser klingt und nicht nur lauter"));
    addAndMakeVisible (autoGain);
    refreshTopBar();

    addAndMakeVisible (stems);

    punch.slider.getProperties().set ("extreme", false);
    smash.slider.getProperties().set ("extreme", true);

    tone.setTooltip (String::fromUTF8 ("Klangfarbe der ganzen Summe: links dunkler, rechts heller"));
    lowShelf.setTooltip (String::fromUTF8 ("Bass-Kuhschwanz bei 90 Hz"));
    highShelf.setTooltip (String::fromUTF8 ("Höhen-Kuhschwanz bei 10 kHz (Luft)"));
    sub.setTooltip (String::fromUTF8 ("Erzeugt einen Unterton eine Oktave tiefer – mehr Fundament für Kick und Toms"));
    tight.setTooltip (String::fromUTF8 ("Strafft den Bassbereich: nimmt Dröhnen und langes Ausklingen raus"));
    lowFreq.setTooltip (String::fromUTF8 ("Arbeitsfrequenz für SUB und TIGHT"));
    punch.setTooltip (String::fromUTF8 ("Ein Regler für alles: Anschlag, Glue, Parallel-Kompression und ab ca. 70 % auch SMASH. 0 % = neutral"));
    glue.setTooltip (String::fromUTF8 ("Bus-Kompressor, der das Set zusammenklebt"));
    glueAtt.setTooltip (String::fromUTF8 ("Kurz = Anschläge werden mitgedrückt, lang = Anschläge bleiben stehen"));
    glueRel.setTooltip (String::fromUTF8 ("Wie schnell der Kompressor wieder loslässt"));
    glueScHp.setTooltip (String::fromUTF8 ("Bässe unterhalb dieser Frequenz lösen den Kompressor nicht aus – verhindert Pumpen durch die Kick"));
    parDrive.setTooltip (String::fromUTF8 ("Wie hart der parallele Zweig komprimiert wird"));
    parMix.setTooltip (String::fromUTF8 ("Wie viel vom stark komprimierten Zweig unter die Summe gemischt wird (New-York-Kompression)"));
    smash.setTooltip (String::fromUTF8 ("Extremer Brickwall-Zweig mit Verzerrung – holt Raum und Ausklang brutal nach vorne"));
    ceiling.setTooltip (String::fromUTF8 ("Höchster Ausgangspegel – der Limiter lässt nichts darüber"));
    output.setTooltip (String::fromUTF8 ("Ausgangspegel"));
    limiterOn.setTooltip (String::fromUTF8 ("Limiter an/aus"));

    for (Component* c : std::initializer_list<Component*> { &tone, &sub, &tight, &punch, &glue, &parDrive, &parMix, &smash,
                                                            &lowShelf, &highShelf, &lowFreq, &glueAtt, &glueRel, &glueScHp,
                                                            &ceiling, &output, &glueRatio, &limiterOn, &meters })
        addAndMakeVisible (*c);
}

void DMContent::refreshTopBar()
{
    btnA.setToggleState (proc.activeSlot() == 0, dontSendNotification);
    btnB.setToggleState (proc.activeSlot() == 1, dontSendNotification);
    btnCopy.setButtonText (proc.activeSlot() == 0 ? "A > B" : "B > A");
}

void DMContent::paint (Graphics& g)
{
    cache.draw (g, *this, [this] (Graphics& cg)
    {
        drawBackground (cg, getLocalBounds().toFloat());
        drawHeader (cg, logo, getWidth(), getHeight());
        drawGlassCard (cg, lay::stemCard, "", "STEMS");
        drawGlassCard (cg, lay::sumCard, "", "SUM");
        drawSection (cg, lay::secTone,  "TONE");
        drawSection (cg, lay::secLow,   "LOW-END");
        drawSection (cg, lay::secPunch, "");
        drawSection (cg, lay::secGlue,  "GLUE");
        drawSection (cg, lay::secLimit, "LIMITER");
        drawSection (cg, lay::secPar,   "PARALLEL");
        drawSection (cg, lay::secSmash, "SMASH");
    });
}

void DMContent::resized()
{
    // Top-Leiste
    presetBox.setBounds (520, 22, 170, 26);
    btnA.setBounds (704, 22, 34, 26);
    btnB.setBounds (742, 22, 34, 26);
    btnCopy.setBounds (780, 22, 58, 26);
    autoGain.setBounds (852, 22, 112, 26);

    stems.setBounds (lay::stemCard.reduced (14, 0).withTrimmedTop (34).withTrimmedBottom (12).toNearestInt());

    auto in = [] (Rectangle<float> r) { return r.reduced (12).withTrimmedTop (22).toNearestInt(); };

    // TONE
    { auto r = in (lay::secTone);
      tone.setBounds (r.removeFromLeft (104));
      r.removeFromLeft (8);
      lowShelf.setBounds (r.withHeight (30).translated (0, 20));
      highShelf.setBounds (r.withHeight (30).translated (0, 72)); }

    // LOW-END
    { auto r = in (lay::secLow);
      auto knobs = r.removeFromTop (106);
      sub.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2));
      tight.setBounds (knobs);
      r.removeFromTop (12);
      lowFreq.setBounds (r.withHeight (30).reduced (8, 0)); }

    // PUNCH + Meter
    { auto r = lay::secPunch.reduced (14).toNearestInt();
      meters.setBounds (r.removeFromBottom (82));
      r.removeFromBottom (6);
      punch.setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), r.getHeight())); }

    // GLUE
    { auto r = in (lay::secGlue);
      glue.setBounds (r.removeFromTop (86).withSizeKeepingCentre (90, 86));
      r.removeFromTop (6);
      glueRatio.setBounds (r.removeFromTop (22));
      r.removeFromTop (6);
      glueAtt.setBounds (r.removeFromTop (28)); r.removeFromTop (3);
      glueRel.setBounds (r.removeFromTop (28)); r.removeFromTop (3);
      glueScHp.setBounds (r.removeFromTop (28)); }

    // LIMITER
    { auto r = lay::secLimit.reduced (12).toNearestInt();
      limiterOn.setBounds (r.getRight() - 46, r.getY() - 2, 46, 20);
      r.removeFromTop (22);
      auto row = r.removeFromTop (30);
      ceiling.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4));
      row.removeFromLeft (8);
      output.setBounds (row); }

    // PARALLEL
    { auto r = in (lay::secPar);
      parDrive.setBounds (r.removeFromLeft (r.getWidth() / 2));
      parMix.setBounds (r); }

    // SMASH
    { auto r = in (lay::secSmash);
      smash.setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), r.getHeight())); }
}

void DMContent::tick()
{
    meters.setValues (proc.mGrGlue.exchange (0.0f), proc.mGrSmash.exchange (0.0f), proc.mGrLim.exchange (0.0f),
                      proc.mAutoGain.load(), proc.mInPeak.exchange (0.0f), proc.mOutPeak.exchange (0.0f));
    if (presetBox.getSelectedId() != proc.currentPreset + 1) presetBox.setSelectedId (proc.currentPreset + 1, dontSendNotification);
    if (btnA.getToggleState() != (proc.activeSlot() == 0)) refreshTopBar();
}

//==============================================================================
KMDrummasterEditor::KMDrummasterEditor (KMDrummasterProcessor& p)
    : AudioProcessorEditor (&p), content (std::make_unique<DMContent> (p))
{
    darkFlag() = true;
    ++themeVersion();
    lnf.applyTheme();
    setLookAndFeel (&lnf);
    addAndMakeVisible (*content);
    content->setSize (W, H);
    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 3 / 2, H * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / H);
    setSize (W * 9 / 10, H * 9 / 10);
    startTimerHz (30);
}

KMDrummasterEditor::~KMDrummasterEditor() { stopTimer(); setLookAndFeel (nullptr); }

void KMDrummasterEditor::resized()
{
    content->setTransform (AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H));
}

void KMDrummasterEditor::timerCallback() { if (content) content->tick(); }
