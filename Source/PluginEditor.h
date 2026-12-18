// KieseMusic Drummaster – Oberfläche
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "KMGui.h"

// Meter-Leiste unter PUNCH: Gain-Reduktion von Glue, Smash, Limiter + Auto-Gain
class DMMeters : public juce::Component
{
public:
    void setValues (float glue, float smash, float lim, float ag, float inPk, float outPk);
    void paint (juce::Graphics&) override;
private:
    float g = 0, s = 0, l = 0, a = 0, in = -60, out = -60;
};

// Platzhalter für die Stem-Reihe (Phase 2)
class DMStemRow : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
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

    DMStemRow stems;

    kmui::Knob tone, sub, tight, punch, glue, parDrive, parMix, smash;
    kmui::MiniSlider lowShelf, highShelf, lowFreq, glueAtt, glueRel, glueScHp, ceiling, output;
    kmui::Segments glueRatio;
    kmui::Toggle limiterOn;
    DMMeters meters;

    juce::TooltipWindow tips { this, 600 };
};

class KMDrummasterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 700;
    explicit KMDrummasterEditor (KMDrummasterProcessor&);
    ~KMDrummasterEditor() override;
    void resized() override;

private:
    void timerCallback() override;
    kmui::LookAndFeel lnf;
    std::unique_ptr<DMContent> content;
};
