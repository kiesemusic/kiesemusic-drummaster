// KieseMusic Drummaster – Oberfläche
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "KMGui.h"

// Ein Kanalzug der Stem-Reihe: Hit-LED, Name, Pegel-Fader, Solo/Mute
class DMStemStrip : public juce::Component
{
public:
    DMStemStrip (KMDrummasterProcessor&, int stem);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setLed (float v) { if (std::abs (v - led) > 0.02f) { led = v; repaint (getLocalBounds().removeFromTop (30)); } }
private:
    int stem;
    float led = 0.0f;
    kmui::Fader level;
    juce::TextButton solo { "S" }, mute { "M" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAtt, muteAtt;
};

// Großes Gain-Reduction-Display der Drum Engine
class DMEngineScreen : public juce::Component
{
public:
    void setValues (float gr, float dens, int character);
    void paint (juce::Graphics&) override;
private:
    float gr = 0, dens = 0, grPeak = 0; int ch = 0;
    std::array<float, 120> hist {}; int histPos = 0;
};

// Pegel-Meter unten rechts
class DMMeters : public juce::Component
{
public:
    void setValues (float inPk, float outPk, float peakGr, float ag);
    void paint (juce::Graphics&) override;
private:
    float in = -60, out = -60, pg = 0, ag = 0;
};

class DMContent : public juce::Component
{
public:
    DMContent (KMDrummasterProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
private:
    void refreshTopBar();

    KMDrummasterProcessor& proc;
    juce::Image logo;
    kmui::BackgroundCache cache;

    juce::ComboBox presetBox;
    juce::TextButton btnA { "A" }, btnB { "B" }, btnCopy;
    kmui::Toggle autoGain;

    // Stems
    std::vector<std::unique_ptr<DMStemStrip>> strips;
    juce::TextButton learnBtn { "LEARN" }, learnReset { "RESET" }, modeFast { "FAST" }, modeHq { "HQ" };
    kmui::Knob modern;
    juce::String learnText;

    // Drum Engine
    DMEngineScreen screen;
    kmui::Knob compress, punch, glue, density, attack, release, drive, mix;
    kmui::Segments character;
    kmui::Toggle tProtect, cProtect, antiPump, adaptSC, stereoLock;

    // Tone / Low-End / Peak
    kmui::Knob tone, sub, tight;
    kmui::MiniSlider lowShelf, highShelf, lowFreq, clip, ceiling, output;
    kmui::Toggle limiterOn;
    DMMeters meters;

    juce::TooltipWindow tips { this, 600 };
    std::array<float, dm::kNumStems> leds {};
};

class KMDrummasterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int W = 1100, H = 800;
    explicit KMDrummasterEditor (KMDrummasterProcessor&);
    ~KMDrummasterEditor() override;
    void resized() override;
private:
    void timerCallback() override;
    kmui::LookAndFeel lnf;
    std::unique_ptr<DMContent> content;
};
