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

static String u8 (const char* s) { return String::fromUTF8 (s); }

//==============================================================================
namespace lay
{
    const Rectangle<float> stemCard   { 16, 74, 1068, 222 };
    const Rectangle<float> engCard    { 16, 306, 1068, 300 };
    const Rectangle<float> bottomCard { 16, 616, 1068, 156 };
    const Rectangle<float> secTone    { 30, 650, 262, 112 };
    const Rectangle<float> secLow     { 302, 650, 262, 112 };
    const Rectangle<float> secPeak    { 574, 650, 262, 112 };
    const Rectangle<float> secMeter   { 846, 650, 224, 112 };
    const Rectangle<float> secModern  { 796, 108, 274, 178 };
}

static void drawSection (Graphics& g, Rectangle<float> r, const String& title)
{
    const auto& t = th();
    g.setColour (t.well); g.fillRoundedRectangle (r, 14.0f);
    g.setColour (t.wellBorder); g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (t.text); g.setFont (font (11.0f));
        g.drawText (title, r.getX() + 14, r.getY() + 8, r.getWidth() - 28, 16, Justification::centredLeft);
    }
}

static void drawHeader (Graphics& g, const Image& logo, int width, int height, int latencyMs)
{
    const auto& t = th();
    if (logo.isValid()) g.drawImage (logo, Rectangle<float> (18, 8, 104, 52), RectanglePlacement::xLeft | RectanglePlacement::yMid);
    GlyphArrangement ga; ga.addLineOfText (font (24.0f), "DRUMMASTER", 0, 0);
    Path title; ga.createPath (title);
    auto tb = title.getBounds();
    title.applyTransform (AffineTransform::translation (136 - tb.getX(), 28 - tb.getCentreY()));
    tb = title.getBounds();
    g.setGradientFill (ColourGradient (col::gold, tb.getX(), 0, col::red, tb.getRight(), 0, false));
    g.fillPath (title);
    g.setColour (t.dim); g.setFont (font (9.0f));
    g.drawText ("ADAPTIVE DRUM ENGINE", Rectangle<float> (tb.getX(), tb.getBottom() + 4, tb.getWidth(), 11), Justification::centred);
    g.setColour (t.dim.withAlpha (0.8f)); g.setFont (font (9.5f, false));
    g.drawText ("kiesemusic.de", Rectangle<int> (18, height - 26, width - 36, 24), Justification::centredRight);
    (void) latencyMs;
}

//==============================================================================
DMStemStrip::DMStemStrip (KMDrummasterProcessor& p, int s)
    : stem (s), level (p.apvts, dmid::stemLevel (s), dm::stemName (s))
{
    addAndMakeVisible (level);
    for (auto* b : { &solo, &mute })
    {
        b->setClickingTogglesState (true);
        b->setColour (TextButton::buttonOnColourId, b == &solo ? col::gold : col::red);
        addAndMakeVisible (*b);
    }
    soloAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, dmid::stemSolo (s), solo);
    muteAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, dmid::stemMute (s), mute);
    solo.setTooltip (u8 ("Solo: nur diesen Stem hören"));
    mute.setTooltip (u8 ("Mute: diesen Stem stummschalten"));
    level.setTooltip (u8 ("Lautstärke dieses Stems in der Summe (ganz unten = aus)"));
}

void DMStemStrip::paint (Graphics& g)
{
    const auto& t = th();
    auto r = getLocalBounds().toFloat().reduced (4, 0);
    g.setColour (t.well); g.fillRoundedRectangle (r, 12.0f);
    g.setColour (t.wellBorder); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
    auto ledR = Rectangle<float> (r.getX() + 10, r.getY() + 10, 10, 10);
    g.setColour (t.dim.withAlpha (0.35f)); g.fillEllipse (ledR);
    if (led > 0.01f)
    {
        g.setColour (col::orange.withAlpha (led)); g.fillEllipse (ledR);
        g.setColour (col::gold.withAlpha (led * 0.35f)); g.fillEllipse (ledR.expanded (4));
    }
}

void DMStemStrip::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    auto btns = r.removeFromBottom (22);
    solo.setBounds (btns.removeFromLeft (btns.getWidth() / 2 - 2));
    btns.removeFromLeft (4);
    mute.setBounds (btns);
    r.removeFromBottom (4);
    r.removeFromTop (8);
    level.setBounds (r);
}

//==============================================================================
void DMEngineScreen::setValues (float g, float d, int c)
{
    gr = jmax (g, gr * 0.8f); dens = jmax (d, dens * 0.8f); ch = c;
    grPeak = jmax (g, grPeak - 0.08f);
    hist[(size_t) histPos] = g; histPos = (histPos + 1) % (int) hist.size();
    repaint();
}

void DMEngineScreen::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawScreen (g, r, 12.0f);
    auto in = r.reduced (14, 10);
    screenText (g, in.removeFromTop (16), "GAIN REDUCTION", Justification::centredLeft, 9.5f, col::sText);
    g.setColour (col::sText); g.setFont (font (30.0f));
    g.drawText ((gr < 0.05f ? String ("0.0") : "-" + String (gr, 1)) + " dB", in.removeFromTop (40), Justification::centredLeft);

    auto graph = in.removeFromTop (92);
    g.setColour (col::sDim.withAlpha (0.25f));
    for (int k = 1; k < 4; ++k) g.drawHorizontalLine ((int) (graph.getY() + graph.getHeight() * k / 4.0f), graph.getX(), graph.getRight());
    Path p;
    const int n = (int) hist.size();
    for (int i = 0; i < n; ++i)
    {
        const float v = jlimit (0.0f, 1.0f, hist[(size_t) ((histPos + i) % n)] / 15.0f);
        const float x = graph.getX() + graph.getWidth() * i / (float) (n - 1), y = graph.getY() + graph.getHeight() * v;
        if (i == 0) p.startNewSubPath (x, graph.getY());
        p.lineTo (x, y);
    }
    p.lineTo (graph.getRight(), graph.getY()); p.closeSubPath();
    g.setColour (col::orange.withAlpha (0.35f)); g.fillPath (p);
    g.setColour (col::orange); g.strokePath (p, PathStrokeType (1.4f));
    screenText (g, graph.removeFromBottom (12).removeFromRight (40), "-15 dB", Justification::centredRight, 8.5f, col::sDim);

    in.removeFromTop (8);
    auto row = in.removeFromTop (16);
    screenText (g, row.removeFromLeft (70), "DENSITY", Justification::centredLeft, 9.5f, col::sText);
    drawBar (g, row.reduced (2, 5), dens / 6.0f);
    in.removeFromTop (4);
    screenText (g, in.removeFromTop (16), "CHARACTER  " + String (dm::characterName (ch)), Justification::centredLeft, 9.5f, col::sText);
}

//==============================================================================
void DMMeters::setValues (float inPk, float outPk, float peakGr, float a)
{
    in  = jmax (Decibels::gainToDecibels (inPk, -60.0f), in - 1.5f);
    out = jmax (Decibels::gainToDecibels (outPk, -60.0f), out - 1.5f);
    pg = jmax (peakGr, pg * 0.85f); ag = a;
    repaint();
}

void DMMeters::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawScreen (g, r, 10.0f);
    auto inner = r.reduced (12, 8);
    const float rowH = inner.getHeight() / 4.0f;
    auto bar = [&] (int row, const String& name, float v, float maxV, const String& txt)
    {
        auto rr = inner.withHeight (rowH).translated (0, rowH * row);
        screenText (g, rr.removeFromLeft (44), name, Justification::centredLeft, 9.0f, col::sText);
        screenText (g, rr.removeFromRight (56), txt, Justification::centredRight, 9.0f, col::sText);
        drawBar (g, rr.reduced (4, rr.getHeight() * 0.5f - 3.0f), v / maxV);
    };
    bar (0, "IN", in + 60, 60, String (in, 1) + " dB");
    bar (1, "OUT", out + 60, 60, String (out, 1) + " dB");
    bar (2, "PEAK", pg, 6, pg < 0.05f ? String ("0.0 dB") : "-" + String (pg, 1) + " dB");
    screenText (g, inner.withHeight (rowH).translated (0, rowH * 3), "AUTO-GAIN  " + String (ag >= 0 ? "+" : "") + String (ag, 1) + " dB",
                Justification::centredLeft, 9.0f, col::sText);
}

//==============================================================================
DMContent::DMContent (KMDrummasterProcessor& p)
    : proc (p),
      autoGain (p.apvts, dmid::autoGain, "AUTO-GAIN"),
      modern (p.apvts, dmid::modern, "MODERN", 13.0f),
      compress (p.apvts, dmid::compress, "COMPRESS", 12.0f), punch (p.apvts, dmid::punch, "PUNCH", 12.0f),
      glue (p.apvts, dmid::glue, "GLUE", 12.0f), density (p.apvts, dmid::density, "DENSITY", 12.0f),
      attack (p.apvts, dmid::attack, "ATTACK"), release (p.apvts, dmid::release, "RELEASE"),
      drive (p.apvts, dmid::drive, "DRIVE"), mix (p.apvts, dmid::mix, "MIX"),
      character (p.apvts, dmid::character, { "CLEAN", "VCA", "FET", "TUBE", "TAPE", "CRUSH" }),
      tProtect (p.apvts, dmid::tProtect, "TRANSIENT PROTECT"), cProtect (p.apvts, dmid::cProtect, "CYMBAL PROTECT"),
      antiPump (p.apvts, dmid::antiPump, "ANTI-PUMPING"), adaptSC (p.apvts, dmid::adaptSC, "ADAPTIVE SC"),
      stereoLock (p.apvts, dmid::stereoLock, "STEREO LOCK"),
      tone (p.apvts, dmid::tone, "TONE"), sub (p.apvts, dmid::sub, "SUB"), tight (p.apvts, dmid::tight, "TIGHT"),
      lowShelf (p.apvts, dmid::lowShelf, "LOW 90 Hz"), highShelf (p.apvts, dmid::highShelf, "HIGH 10 kHz"), lowFreq (p.apvts, dmid::lowFreq, "FREQ"),
      clip (p.apvts, dmid::clip, "SOFT CLIP"), ceiling (p.apvts, dmid::ceiling, "CEILING"), output (p.apvts, dmid::output, "OUTPUT"),
      limiterOn (p.apvts, dmid::limiter, "LIMITER")
{
    logo = kmLogo();

    for (auto& pr : dm::factoryPresets()) presetBox.addItem (pr.name, presetBox.getNumItems() + 1);
    presetBox.setSelectedId (proc.currentPreset + 1, dontSendNotification);
    presetBox.setTooltip (u8 ("Werks-Presets"));
    presetBox.onChange = [this] { proc.applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);
    btnA.onClick = [this] { proc.switchSlot (0); refreshTopBar(); };
    btnB.onClick = [this] { proc.switchSlot (1); refreshTopBar(); };
    btnCopy.onClick = [this] { proc.copyToOtherSlot(); };
    btnCopy.setTooltip (u8 ("Aktuelle Einstellung in den anderen Slot kopieren"));
    for (auto* b : { &btnA, &btnB, &btnCopy }) addAndMakeVisible (*b);
    autoGain.setTooltip (u8 ("Hält die Lautheit gleich, egal wie stark du bearbeitest"));
    addAndMakeVisible (autoGain);
    refreshTopBar();

    for (int s = 0; s < dm::kNumStems; ++s) { strips.push_back (std::make_unique<DMStemStrip> (p, s)); addAndMakeVisible (*strips.back()); }
    learnBtn.setTooltip (u8 ("Hört 12 Sekunden zu und lernt die echten Kick-, Snare- und HiHat-Spektren dieses Songs. Song dabei abspielen!"));
    learnBtn.onClick = [this] { proc.requestLearn(); };
    learnReset.setTooltip (u8 ("Gelerntes vergessen und mit den Standard-Spektren arbeiten"));
    learnReset.onClick = [this] { proc.requestLearnReset(); };
    modeFast.setToggleState (true, dontSendNotification);
    modeFast.setColour (TextButton::buttonOnColourId, col::orange);
    modeFast.setTooltip (u8 ("FAST: Trennung per DSP in Echtzeit"));
    modeHq.setEnabled (false);
    modeHq.setTooltip (u8 ("HQ: KI-Trennung – folgt in einer späteren Version"));
    for (auto* b : { &learnBtn, &learnReset, &modeFast, &modeHq }) addAndMakeVisible (*b);
    modern.setTooltip (u8 ("Mischt die KieseMusic-Samples auf Kick und Snare – je weiter rechts, desto mehr Sample und weniger Original. "
                           "Anschlagsstärke wird erkannt, Phase wird ausgerichtet, die Summe bleibt gleich laut."));
    addAndMakeVisible (modern);

    compress.setTooltip (u8 ("Intensität der Hauptkompression (Schwelle läuft automatisch mit dem Song mit)"));
    punch.setTooltip (u8 ("Wie stark Anschläge vor der Kompression geschützt werden – der Körper wird verdichtet, der Attack bleibt stehen"));
    glue.setTooltip (u8 ("Zusammenhalt: mehr = ruhigeres, langsameres Regelverhalten, das Set klebt zusammen"));
    density.setTooltip (u8 ("Verdichtet die durchschnittliche Energie (langsame zweite Stufe)"));
    attack.setTooltip (u8 ("Ganz links = AUTO (passt sich an Einzelschlag, Groove und Dichte an)"));
    release.setTooltip (u8 ("Ganz links = AUTO (Fast/Medium/Slow, je nach Groove)"));
    drive.setTooltip (u8 ("Stärke der Sättigung des gewählten Characters (wächst leicht mit der Kompression)"));
    mix.setTooltip (u8 ("Parallelkompression: trocken <-> bearbeitet (phasenrichtig)"));
    character.setTooltip (u8 ("Klangcharakter: Clean, VCA (straff), FET (aggressiv), Tube (rund), Tape (weich), Crush (dreckiger Room)"));
    tProtect.setTooltip (u8 ("Schützt Anschläge vor der Kompression (Stärke über PUNCH)"));
    cProtect.setTooltip (u8 ("HiHat und Becken bekommen dank Stem-Trennung nur einen Teil der Kompression – kein Becken-Pumpen"));
    antiPump.setTooltip (u8 ("Verhindert schnelles Auf- und Abschwellen, solange Becken durchklingen"));
    adaptSC.setTooltip (u8 ("Sub-lastige Kicks und Dauer-Becken lösen nicht überproportional aus"));
    stereoLock.setTooltip (u8 ("Beide Kanäle gleich regeln – das Stereobild bleibt stabil"));
    for (Component* c : std::initializer_list<Component*> { &screen, &compress, &punch, &glue, &density, &attack, &release, &drive, &mix,
                                                            &character, &tProtect, &cProtect, &antiPump, &adaptSC, &stereoLock })
        addAndMakeVisible (*c);

    tone.setTooltip (u8 ("Klangfarbe der Summe: links dunkler, rechts heller"));
    sub.setTooltip (u8 ("Unterton eine Oktave tiefer – mehr Fundament"));
    tight.setTooltip (u8 ("Strafft den Bass: nimmt Dröhnen und langes Ausklingen raus"));
    clip.setTooltip (u8 ("Übersampelter Soft-Clipper: maximale Spitzenreduktion in dB (OFF = aus)"));
    ceiling.setTooltip (u8 ("Höchster Ausgangspegel"));
    for (Component* c : std::initializer_list<Component*> { &tone, &sub, &tight, &lowShelf, &highShelf, &lowFreq, &clip, &ceiling, &output, &limiterOn, &meters })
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
        drawHeader (cg, logo, getWidth(), getHeight(), proc.latencyMs());
        drawGlassCard (cg, lay::stemCard, "", "STEMS");
        drawGlassCard (cg, lay::engCard, "", "DRUM ENGINE");
        drawGlassCard (cg, lay::bottomCard, "", "TONE  /  LOW-END  /  OUTPUT");
        drawSection (cg, lay::secModern, "STEM ENGINE");
        drawSection (cg, lay::secTone, "TONE");
        drawSection (cg, lay::secLow, "LOW-END");
        drawSection (cg, lay::secPeak, "PEAK");
    });
    g.setColour (th().dim.withAlpha (0.8f)); g.setFont (font (9.5f, false));
    g.drawText ("KieseMusic Drummaster v0.2  |  Latenz " + String (proc.latencyMs()) + " ms (wird vom Host ausgeglichen)",
                Rectangle<int> (18, getHeight() - 26, getWidth() - 300, 24), Justification::centredLeft);
    g.setColour (th().dim); g.setFont (font (9.0f, false));
    g.drawText (learnText, Rectangle<float> (lay::secModern.getX() + 14, lay::secModern.getY() + 62, 140, 14), Justification::centredLeft);
}

void DMContent::resized()
{
    presetBox.setBounds (560, 22, 180, 26);
    btnA.setBounds (754, 22, 34, 26); btnB.setBounds (792, 22, 34, 26); btnCopy.setBounds (830, 22, 58, 26);
    autoGain.setBounds (956, 22, 112, 26);

    const float x0 = 30, x1 = 784, sw = (x1 - x0) / dm::kNumStems;
    for (int s = 0; s < dm::kNumStems; ++s)
        strips[(size_t) s]->setBounds (Rectangle<float> (x0 + s * sw, 108, sw, 178).toNearestInt());
    {
        auto r = lay::secModern.reduced (12).withTrimmedTop (20).toNearestInt();
        auto top = r.removeFromTop (24);
        learnBtn.setBounds (top.removeFromLeft (70)); top.removeFromLeft (4);
        learnReset.setBounds (top.removeFromLeft (52));
        top.removeFromLeft (14);
        modeFast.setBounds (top.removeFromLeft (52)); top.removeFromLeft (4);
        modeHq.setBounds (top.removeFromLeft (44));
        r.removeFromTop (22);
        modern.setBounds (r.withSizeKeepingCentre (150, r.getHeight() + 10).translated (0, -6));
    }

    screen.setBounds (30, 340, 232, 254);
    const int kx = 276, kw = 136;
    compress.setBounds (kx + 0 * kw, 338, kw, 128);
    punch.setBounds    (kx + 1 * kw, 338, kw, 128);
    glue.setBounds     (kx + 2 * kw, 338, kw, 128);
    density.setBounds  (kx + 3 * kw, 338, kw, 128);
    character.setBounds (kx + 10, 486, 4 * kw - 20, 26);
    attack.setBounds  (836, 338, 112, 104); release.setBounds (950, 338, 112, 104);
    drive.setBounds   (836, 448, 112, 104); mix.setBounds     (950, 448, 112, 104);
    {
        const int ty = 562, tw = 154;
        int x = kx;
        for (auto* t : { &tProtect, &cProtect, &antiPump, &adaptSC, &stereoLock }) { t->setBounds (x, ty, tw - 8, 26); x += tw + 2; }
    }

    { auto r = lay::secTone.reduced (10).withTrimmedTop (16).toNearestInt();
      tone.setBounds (r.removeFromLeft (88)); r.removeFromLeft (6);
      lowShelf.setBounds (r.withHeight (30).translated (0, 6)); highShelf.setBounds (r.withHeight (30).translated (0, 46)); }
    { auto r = lay::secLow.reduced (10).withTrimmedTop (16).toNearestInt();
      sub.setBounds (r.removeFromLeft (80)); tight.setBounds (r.removeFromLeft (80)); r.removeFromLeft (6);
      lowFreq.setBounds (r.withHeight (30).translated (0, 26)); }
    { auto r = lay::secPeak.reduced (10).withTrimmedTop (16).toNearestInt();
      limiterOn.setBounds (r.getRight() - 96, r.getY() - 20, 96, 20);
      auto row1 = r.removeFromTop (34); clip.setBounds (row1.removeFromLeft (row1.getWidth() / 2 - 4)); row1.removeFromLeft (8); ceiling.setBounds (row1);
      r.removeFromTop (6);
      output.setBounds (r.removeFromTop (34).removeFromLeft (r.getWidth() / 2 - 4)); }
    meters.setBounds (lay::secMeter.toNearestInt());
}

void DMContent::tick()
{
    screen.setValues (proc.mGr.exchange (0.0f), proc.mDensity.exchange (0.0f),
                      (int) std::lround (proc.apvts.getRawParameterValue (dmid::character)->load()));
    meters.setValues (proc.mInPeak.exchange (0.0f), proc.mOutPeak.exchange (0.0f), proc.mPeakGr.exchange (0.0f), proc.mAutoGain.load());
    for (int s = 0; s < dm::kNumStems; ++s)
    {
        if (proc.mHit[(size_t) s].exchange (0.0f) > 0.5f) leds[(size_t) s] = 1.0f;
        else leds[(size_t) s] *= 0.82f;
        strips[(size_t) s]->setLed (leds[(size_t) s]);
    }
    String lt = proc.learning.load() ? "LEARN " + String (roundToInt (proc.learnProgress.load() * 100)) + " %"
                                     : (proc.learned.load() ? String ("gelernt") : String ("Standard-Spektren"));
    if (lt != learnText) { learnText = lt; repaint (lay::secModern.toNearestInt()); }
    learnBtn.setToggleState (proc.learning.load(), dontSendNotification);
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
