// KieseMusic Drummaster – Audio-Prozessor
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static const double kRatios[] = { 2.0, 4.0, 10.0 };

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout KMDrummasterProcessor::createLayout()
{
    using P = AudioParameterFloat;
    using R = NormalisableRange<float>;
    std::vector<std::unique_ptr<RangedAudioParameter>> v;

    auto pct = [] (float x, int) { return String (roundToInt (x)) + " %"; };
    auto db  = [] (float x, int) { return (x > 0 ? "+" : "") + String (x, 1) + " dB"; };
    auto hz  = [] (float x, int) { return String (roundToInt (x)) + " Hz"; };
    auto ms  = [] (float x, int) { return x < 1.0f ? String (x, 2) + " ms" : (x < 10.0f ? String (x, 1) + " ms" : String (roundToInt (x)) + " ms"); };
    auto tone = [] (float x, int) { return x == 0.0f ? String ("0") : (x < 0 ? "DARK " + String (roundToInt (-x)) : "BRIGHT " + String (roundToInt (x))); };

    auto add = [&] (const String& id, const String& name, R range, float def, std::function<String (float, int)> fmt)
    {
        v.push_back (std::make_unique<P> (ParameterID { id, 1 }, name, range, def,
                                          AudioParameterFloatAttributes().withStringFromValueFunction (std::move (fmt))));
    };

    add (dmid::punch,     "Punch",          R (0, 100, 0.1f), 0, pct);
    add (dmid::tone,      "Tone",           R (-100, 100, 0.1f), 0, tone);
    add (dmid::lowShelf,  "Low Shelf",      R (-12, 12, 0.1f), 0, db);
    add (dmid::highShelf, "High Shelf",     R (-12, 12, 0.1f), 0, db);
    add (dmid::sub,       "Sub",            R (0, 100, 0.1f), 0, pct);
    add (dmid::tight,     "Tight",          R (0, 100, 0.1f), 0, pct);
    add (dmid::lowFreq,   "Low Freq",       R (40, 120, 1.0f), 60, hz);
    add (dmid::glue,      "Glue",           R (0, 100, 0.1f), 0, pct);
    add (dmid::glueAtt,   "Glue Attack",    R (0.1f, 30.0f, 0.01f, 0.4f), 10, ms);
    add (dmid::glueRel,   "Glue Release",   R (50, 1200, 1.0f, 0.5f), 300, ms);
    v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { dmid::glueRatio, 1 }, "Glue Ratio", StringArray { "2:1", "4:1", "10:1" }, 1));
    add (dmid::glueScHp,  "Glue SC HP",     R (20, 300, 1.0f, 0.5f), 90, hz);
    add (dmid::parDrive,  "Parallel Drive", R (0, 100, 0.1f), 50, pct);
    add (dmid::parMix,    "Parallel Mix",   R (0, 100, 0.1f), 0, pct);
    add (dmid::smash,     "Smash",          R (0, 100, 0.1f), 0, pct);
    add (dmid::ceiling,   "Ceiling",        R (-12, 0, 0.1f), -0.3f, db);
    add (dmid::output,    "Output",         R (-12, 12, 0.1f), 0, db);
    v.push_back (std::make_unique<AudioParameterBool> (ParameterID { dmid::autoGain, 1 }, "Auto Gain", true));
    v.push_back (std::make_unique<AudioParameterBool> (ParameterID { dmid::limiter, 1 }, "Limiter", true));
    return { v.begin(), v.end() };
}

KMDrummasterProcessor::KMDrummasterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KMDrummaster", createLayout())
{
    const String ids[19] = { dmid::punch, dmid::tone, dmid::lowShelf, dmid::highShelf, dmid::sub, dmid::tight, dmid::lowFreq,
                             dmid::glue, dmid::glueAtt, dmid::glueRel, dmid::glueRatio, dmid::glueScHp,
                             dmid::parDrive, dmid::parMix, dmid::smash, dmid::ceiling, dmid::output, dmid::autoGain, dmid::limiter };
    for (int i = 0; i < 19; ++i) p[i] = apvts.getRawParameterValue (ids[i]);
}

bool KMDrummasterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    return l.getMainInputChannelSet() == out;
}

void KMDrummasterProcessor::prepareToPlay (double sampleRate, int)
{
    bus.prepare (sampleRate);
    bus.setParams (readParams());
    setLatencySamples (bus.latencySamples());
}

dm::BusParams KMDrummasterProcessor::readParams() const
{
    dm::BusParams b;
    b.punch       = p[iPunch]->load() / 100.0;
    b.tone        = p[iTone]->load() / 100.0;
    b.lowShelfDb  = p[iLowS]->load();
    b.highShelfDb = p[iHighS]->load();
    b.sub         = p[iSub]->load() / 100.0;
    b.tight       = p[iTight]->load() / 100.0;
    b.lowFreq     = p[iLowF]->load();
    b.glue        = p[iGlue]->load() / 100.0;
    b.glueAttMs   = p[iGlueAtt]->load();
    b.glueRelMs   = p[iGlueRel]->load();
    b.glueRatio   = kRatios[jlimit (0, 2, (int) std::lround (p[iGlueRatio]->load()))];
    b.glueScHp    = p[iGlueScHp]->load();
    b.parDrive    = p[iParDrive]->load() / 100.0;
    b.parMix      = p[iParMix]->load() / 100.0;
    b.smash       = p[iSmash]->load() / 100.0;
    b.ceilingDb   = p[iCeiling]->load();
    b.outputDb    = p[iOutput]->load();
    b.autoGain    = p[iAutoGain]->load() > 0.5f;
    b.limiter     = p[iLimiter]->load() > 0.5f;
    return b;
}

void KMDrummasterProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int nCh = jmin (2, getTotalNumInputChannels()), n = buffer.getNumSamples();
    for (int c = nCh; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    if (nCh == 0 || n == 0) return;

    float inPk = 0.0f;
    for (int c = 0; c < nCh; ++c) inPk = jmax (inPk, buffer.getMagnitude (c, 0, n));

    bus.setParams (readParams());
    bus.process (buffer.getArrayOfWritePointers(), nCh, n);

    float outPk = 0.0f;
    for (int c = 0; c < nCh; ++c) outPk = jmax (outPk, buffer.getMagnitude (c, 0, n));

    mInPeak  = jmax (mInPeak.load(), inPk);      // die Oberfläche setzt nach dem Lesen zurück
    mOutPeak = jmax (mOutPeak.load(), outPk);
    mGrGlue  = jmax (mGrGlue.load(), (float) bus.grGlue);
    mGrSmash = jmax (mGrSmash.load(), (float) bus.grSmash);
    mGrLim   = jmax (mGrLim.load(), (float) bus.grLim);
    mAutoGain = (float) bus.autoGainDb;
}

//==============================================================================
void KMDrummasterProcessor::applyPreset (int index)
{
    const auto& list = dm::factoryPresets();
    if (index < 0 || index >= (int) list.size()) return;
    currentPreset = index;
    const auto& b = list[(size_t) index].p;
    auto set = [this] (const String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };
    int ratioIdx = b.glueRatio <= 2.0 ? 0 : (b.glueRatio <= 4.0 ? 1 : 2);
    set (dmid::punch, (float) b.punch * 100.0f);        set (dmid::tone, (float) b.tone * 100.0f);
    set (dmid::lowShelf, (float) b.lowShelfDb);         set (dmid::highShelf, (float) b.highShelfDb);
    set (dmid::sub, (float) b.sub * 100.0f);            set (dmid::tight, (float) b.tight * 100.0f);
    set (dmid::lowFreq, (float) b.lowFreq);
    set (dmid::glue, (float) b.glue * 100.0f);          set (dmid::glueAtt, (float) b.glueAttMs);
    set (dmid::glueRel, (float) b.glueRelMs);           set (dmid::glueRatio, (float) ratioIdx);
    set (dmid::glueScHp, (float) b.glueScHp);
    set (dmid::parDrive, (float) b.parDrive * 100.0f);  set (dmid::parMix, (float) b.parMix * 100.0f);
    set (dmid::smash, (float) b.smash * 100.0f);
    set (dmid::ceiling, (float) b.ceilingDb);           set (dmid::output, (float) b.outputDb);
    set (dmid::autoGain, b.autoGain ? 1.0f : 0.0f);     set (dmid::limiter, b.limiter ? 1.0f : 0.0f);
}

void KMDrummasterProcessor::switchSlot (int newSlot)
{
    newSlot = jlimit (0, 1, newSlot);
    if (newSlot == slot) return;
    slots[(size_t) slot] = apvts.copyState();
    if (slots[(size_t) newSlot].isValid()) apvts.replaceState (slots[(size_t) newSlot].createCopy());
    slot = newSlot;
}

void KMDrummasterProcessor::copyToOtherSlot()
{
    slots[(size_t) (1 - slot)] = apvts.copyState();
}

//==============================================================================
void KMDrummasterProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("KMDrummasterState");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("preset", currentPreset, nullptr);
    root.setProperty ("slot", slot, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    for (int i = 0; i < 2; ++i)
        if (slots[(size_t) i].isValid())
        {
            ValueTree s ("Slot"); s.setProperty ("index", i, nullptr);
            s.appendChild (slots[(size_t) i].createCopy(), nullptr);
            root.appendChild (s, nullptr);
        }
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void KMDrummasterProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("KMDrummasterState")) return;
    currentPreset = (int) root.getProperty ("preset", 0);
    slot = jlimit (0, 1, (int) root.getProperty ("slot", 0));
    slots = {};
    for (auto child : root)
    {
        if (child.hasType (apvts.state.getType())) apvts.replaceState (child.createCopy());
        else if (child.hasType ("Slot") && child.getNumChildren() > 0)
            slots[(size_t) jlimit (0, 1, (int) child.getProperty ("index", 0))] = child.getChild (0).createCopy();
    }
}

juce::AudioProcessorEditor* KMDrummasterProcessor::createEditor() { return new KMDrummasterEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KMDrummasterProcessor(); }
