// KieseMusic Drummaster – Audio-Prozessor
#include "PluginProcessor.h"
#include "PluginEditor.h"
#if KM_HAS_SAMPLES
 #include "BinaryData.h"
#endif

using namespace juce;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout KMDrummasterProcessor::createLayout()
{
    using P = AudioParameterFloat;
    using R = NormalisableRange<float>;
    std::vector<std::unique_ptr<RangedAudioParameter>> v;

    auto pct = [] (float x, int) { return String (roundToInt (x)) + " %"; };
    auto db  = [] (float x, int) { return (x > 0 ? "+" : "") + String (x, 1) + " dB"; };
    auto hz  = [] (float x, int) { return String (roundToInt (x)) + " Hz"; };
    auto tone = [] (float x, int) { return x == 0.0f ? String ("0") : (x < 0 ? "DARK " + String (roundToInt (-x)) : "BRIGHT " + String (roundToInt (x))); };
    auto attTxt = [] (float x, int) { return x < 0.1f ? String ("AUTO") : (x < 10.0f ? String (x, 1) : String (roundToInt (x))) + " ms"; };
    auto relTxt = [] (float x, int) { return x < 15.0f ? String ("AUTO") : String (roundToInt (x)) + " ms"; };
    auto lvl = [] (float x, int) { return x <= -24.0f ? String ("-inf") : (x > 0 ? "+" : "") + String (x, 1) + " dB"; };

    auto add = [&] (const String& id, const String& name, R range, float def, std::function<String (float, int)> fmt)
    { v.push_back (std::make_unique<P> (ParameterID { id, 1 }, name, range, def, AudioParameterFloatAttributes().withStringFromValueFunction (std::move (fmt)))); };
    auto addB = [&] (const String& id, const String& name, bool def)
    { v.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    // Drum Engine
    add (dmid::compress, "Compress", R (0, 100, 0.1f), 0, pct);
    add (dmid::punch,    "Punch",    R (0, 100, 0.1f), 50, pct);
    add (dmid::glue,     "Glue",     R (0, 100, 0.1f), 50, pct);
    add (dmid::density,  "Density",  R (0, 100, 0.1f), 0, pct);
    add (dmid::attack,   "Attack",   R (0, 50, 0.01f, 0.4f), 0, attTxt);
    add (dmid::release,  "Release",  R (0, 800, 1.0f, 0.5f), 0, relTxt);
    v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { dmid::character, 1 }, "Character", StringArray { "Clean", "VCA", "FET", "Tube", "Tape", "Crush" }, 0));
    add (dmid::drive,    "Drive",    R (0, 100, 0.1f), 30, pct);
    add (dmid::mix,      "Mix",      R (0, 100, 0.1f), 100, pct);
    addB (dmid::tProtect, "Transient Protect", true);
    addB (dmid::cProtect, "Cymbal Protect", true);
    addB (dmid::antiPump, "Anti-Pumping", true);
    addB (dmid::adaptSC,  "Adaptive SC", true);
    addB (dmid::stereoLock, "Stereo Lock", true);

    // Stems
    add (dmid::modern, "Modern", R (0, 100, 0.1f), 0, pct);
    for (int s = 0; s < dm::kNumStems; ++s)
    {
        const String nm = String (dm::stemName (s)).toLowerCase();
        add (dmid::stemLevel (s), nm + " Level", R (-24, 12, 0.1f), 0, lvl);
        addB (dmid::stemMute (s), nm + " Mute", false);
        addB (dmid::stemSolo (s), nm + " Solo", false);
    }

    // Tone / Low-End
    add (dmid::tone,      "Tone",       R (-100, 100, 0.1f), 0, tone);
    add (dmid::lowShelf,  "Low Shelf",  R (-12, 12, 0.1f), 0, db);
    add (dmid::highShelf, "High Shelf", R (-12, 12, 0.1f), 0, db);
    add (dmid::sub,       "Sub",        R (0, 100, 0.1f), 0, pct);
    add (dmid::tight,     "Tight",      R (0, 100, 0.1f), 0, pct);
    add (dmid::lowFreq,   "Low Freq",   R (40, 120, 1.0f), 60, hz);

    // Peak / Output
    add (dmid::clip,    "Clip",    R (0, 6, 0.1f), 0, [] (float x, int) { return x < 0.05f ? String ("OFF") : String (x, 1) + " dB"; });
    add (dmid::ceiling, "Ceiling", R (-12, 0, 0.1f), -0.3f, db);
    add (dmid::output,  "Output",  R (-12, 12, 0.1f), 0, db);
    addB (dmid::limiter, "Limiter", true);
    addB (dmid::autoGain, "Auto Gain", true);
    return { v.begin(), v.end() };
}

KMDrummasterProcessor::KMDrummasterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KMDrummaster", createLayout())
{
    loadSampleBanks();
}

void KMDrummasterProcessor::loadSampleBanks()
{
   #if KM_HAS_SAMPLES
    FlacAudioFormat flac;
    auto load = [&] (const String& inst)
    {
        std::vector<dm::SampleLayer> bank;
        for (int vel : { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 127 })
        {
            const String res = inst + "_v" + String (vel).paddedLeft ('0', 3) + "_flac";
            int size = 0;
            const char* data = BinaryData::getNamedResource (res.toRawUTF8(), size);
            if (data == nullptr) return std::vector<dm::SampleLayer> {};
            std::unique_ptr<AudioFormatReader> rd (flac.createReaderFor (new MemoryInputStream (data, (size_t) size, false), true));
            if (rd == nullptr) return std::vector<dm::SampleLayer> {};
            AudioBuffer<float> buf ((int) rd->numChannels, (int) rd->lengthInSamples);
            rd->read (&buf, 0, (int) rd->lengthInSamples, 0, true, true);
            dm::SampleLayer l; l.velocity = vel;
            l.L.assign (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());
            const int rc = buf.getNumChannels() > 1 ? 1 : 0;
            l.R.assign (buf.getReadPointer (rc), buf.getReadPointer (rc) + buf.getNumSamples());
            bank.push_back (std::move (l));
        }
        return bank;
    };
    chain.setSampleBanks (load ("kick"), load ("snare"), 48000.0);
   #endif
}

bool KMDrummasterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    return l.getMainInputChannelSet() == out;
}

void KMDrummasterProcessor::prepareToPlay (double sampleRate, int)
{
    {
        const SpinLock::ScopedLockType sl (templLock);
        if (! templShared.empty()) chain.setSavedTemplates (templShared);
    }
    chain.prepare (sampleRate);
    chain.setParams (readParams());
    setLatencySamples (chain.latencySamples());
    latencyMsValue = (int) std::lround (chain.latencySamples() * 1000.0 / sampleRate);
}

dm::ChainParams KMDrummasterProcessor::readParams() const
{
    auto f = [this] (const String& id) { return apvts.getRawParameterValue (id)->load(); };
    auto b = [&] (const String& id) { return f (id) > 0.5f; };
    dm::ChainParams p;
    p.eng.compress  = f (dmid::compress) / 100.0;
    p.eng.punch     = f (dmid::punch) / 100.0;
    p.eng.glue      = f (dmid::glue) / 100.0;
    p.eng.density   = f (dmid::density) / 100.0;
    p.eng.attackMs  = f (dmid::attack) < 0.1f ? 0.0 : f (dmid::attack);
    p.eng.releaseMs = f (dmid::release) < 15.0f ? 0.0 : f (dmid::release);
    p.eng.character = jlimit (0, dm::kNumCharacters - 1, (int) std::lround (f (dmid::character)));
    p.eng.drive     = f (dmid::drive) / 100.0;
    p.eng.mix       = f (dmid::mix) / 100.0;
    p.eng.transientProtect = b (dmid::tProtect);
    p.eng.cymbalProtect    = b (dmid::cProtect);
    p.eng.antiPump         = b (dmid::antiPump);
    p.eng.adaptiveSC       = b (dmid::adaptSC);
    p.eng.stereoLock       = b (dmid::stereoLock);
    p.modern = f (dmid::modern) / 100.0;
    for (int s = 0; s < dm::kNumStems; ++s)
    {
        const float lv = f (dmid::stemLevel (s));
        p.stemDb[(size_t) s] = lv <= -24.0f ? -200.0 : lv;
        p.mute[(size_t) s] = b (dmid::stemMute (s));
        p.solo[(size_t) s] = b (dmid::stemSolo (s));
    }
    p.tone = f (dmid::tone) / 100.0; p.lowShelfDb = f (dmid::lowShelf); p.highShelfDb = f (dmid::highShelf);
    p.sub = f (dmid::sub) / 100.0; p.tight = f (dmid::tight) / 100.0; p.lowFreq = f (dmid::lowFreq);
    p.clipDb = f (dmid::clip); p.ceilingDb = f (dmid::ceiling); p.outputDb = f (dmid::output);
    p.limiter = b (dmid::limiter); p.autoGain = b (dmid::autoGain);
    return p;
}

void KMDrummasterProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int nCh = jmin (2, getTotalNumInputChannels()), n = buffer.getNumSamples();
    for (int c = nCh; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    if (nCh == 0 || n == 0) return;

    // LEARN-Steuerung und geladene Spektren (nur hier im Audio-Thread angewendet)
    if (learnRequest.exchange (false)) chain.startLearn (12.0);
    if (learnResetRequest.exchange (false)) { chain.resetLearn(); const SpinLock::ScopedTryLockType tl (templLock); if (tl.isLocked()) templShared.clear(); }
    {
        const SpinLock::ScopedTryLockType tl (templLock);
        if (tl.isLocked() && templPendingSet) { chain.setSavedTemplates (templPending); templPendingSet = false; }
    }

    float inPk = 0.0f;
    for (int c = 0; c < nCh; ++c) inPk = jmax (inPk, buffer.getMagnitude (c, 0, n));

    chain.setParams (readParams());
    chain.process (buffer.getArrayOfWritePointers(), nCh, n);

    float outPk = 0.0f;
    for (int c = 0; c < nCh; ++c) outPk = jmax (outPk, buffer.getMagnitude (c, 0, n));

    const bool nowLearning = chain.learning();
    if (wasLearning && ! nowLearning && chain.hasLearned())
    {
        const SpinLock::ScopedTryLockType tl (templLock);
        if (tl.isLocked()) templShared = chain.exportTemplates();
    }
    wasLearning = nowLearning;
    learning = nowLearning; learned = chain.hasLearned(); learnProgress = chain.learnProgress();

    mInPeak = jmax (mInPeak.load(), inPk);
    mOutPeak = jmax (mOutPeak.load(), outPk);
    mGr = jmax (mGr.load(), (float) chain.meterGr());
    mDensity = jmax (mDensity.load(), (float) chain.meterDensity());
    mPeakGr = jmax (mPeakGr.load(), (float) chain.takePeakGr());
    mAutoGain = (float) chain.meterAutoGain();
    auto& se = chain.stemEngine();
    for (int s = 0; s < dm::kNumStems; ++s) if (se.hit[(size_t) s].exchange (0.0f) > 0.5f) mHit[(size_t) s] = 1.0f;
    mVelKick = chain.modernVelocity (0); mVelSnare = chain.modernVelocity (1);
}

//==============================================================================
void KMDrummasterProcessor::applyPreset (int index)
{
    const auto& list = dm::factoryPresets();
    if (index < 0 || index >= (int) list.size()) return;
    currentPreset = index;
    const auto& p = list[(size_t) index].p;
    auto set = [this] (const String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
        { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (value)); prm->endChangeGesture(); }
    };
    set (dmid::compress, (float) p.eng.compress * 100); set (dmid::punch, (float) p.eng.punch * 100);
    set (dmid::glue, (float) p.eng.glue * 100);         set (dmid::density, (float) p.eng.density * 100);
    set (dmid::attack, (float) p.eng.attackMs);          set (dmid::release, (float) p.eng.releaseMs);
    set (dmid::character, (float) p.eng.character);      set (dmid::drive, (float) p.eng.drive * 100);
    set (dmid::mix, (float) p.eng.mix * 100);
    set (dmid::tProtect, p.eng.transientProtect ? 1.f : 0.f); set (dmid::cProtect, p.eng.cymbalProtect ? 1.f : 0.f);
    set (dmid::antiPump, p.eng.antiPump ? 1.f : 0.f);         set (dmid::adaptSC, p.eng.adaptiveSC ? 1.f : 0.f);
    set (dmid::stereoLock, p.eng.stereoLock ? 1.f : 0.f);
    set (dmid::modern, (float) p.modern * 100);
    for (int s = 0; s < dm::kNumStems; ++s)
    {
        set (dmid::stemLevel (s), (float) jlimit (-24.0, 12.0, p.stemDb[(size_t) s]));
        set (dmid::stemMute (s), p.mute[(size_t) s] ? 1.f : 0.f); set (dmid::stemSolo (s), p.solo[(size_t) s] ? 1.f : 0.f);
    }
    set (dmid::tone, (float) p.tone * 100); set (dmid::lowShelf, (float) p.lowShelfDb); set (dmid::highShelf, (float) p.highShelfDb);
    set (dmid::sub, (float) p.sub * 100);   set (dmid::tight, (float) p.tight * 100);   set (dmid::lowFreq, (float) p.lowFreq);
    set (dmid::clip, (float) p.clipDb); set (dmid::ceiling, (float) p.ceilingDb); set (dmid::output, (float) p.outputDb);
    set (dmid::limiter, p.limiter ? 1.f : 0.f); set (dmid::autoGain, p.autoGain ? 1.f : 0.f);
}

void KMDrummasterProcessor::switchSlot (int newSlot)
{
    newSlot = jlimit (0, 1, newSlot);
    if (newSlot == slot) return;
    slots[(size_t) slot] = apvts.copyState();
    if (slots[(size_t) newSlot].isValid()) apvts.replaceState (slots[(size_t) newSlot].createCopy());
    slot = newSlot;
}

void KMDrummasterProcessor::copyToOtherSlot() { slots[(size_t) (1 - slot)] = apvts.copyState(); }

//==============================================================================
void KMDrummasterProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("KMDrummasterState");
    root.setProperty ("version", 2, nullptr);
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
    {
        const SpinLock::ScopedLockType sl (templLock);
        if (! templShared.empty())
        {
            MemoryBlock mb (templShared.data(), templShared.size() * sizeof (float));
            root.setProperty ("learned", mb.toBase64Encoding(), nullptr);
        }
    }
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void KMDrummasterProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("KMDrummasterState")) return;
    if ((int) root.getProperty ("version", 1) < 2) return;          // v0.1-Zustände passen nicht mehr
    currentPreset = (int) root.getProperty ("preset", 0);
    slot = jlimit (0, 1, (int) root.getProperty ("slot", 0));
    slots = {};
    for (auto child : root)
    {
        if (child.hasType (apvts.state.getType())) apvts.replaceState (child.createCopy());
        else if (child.hasType ("Slot") && child.getNumChildren() > 0)
            slots[(size_t) jlimit (0, 1, (int) child.getProperty ("index", 0))] = child.getChild (0).createCopy();
    }
    if (root.hasProperty ("learned"))
    {
        MemoryBlock mb; mb.fromBase64Encoding (root.getProperty ("learned").toString());
        std::vector<float> t (mb.getSize() / sizeof (float));
        std::memcpy (t.data(), mb.getData(), t.size() * sizeof (float));
        const SpinLock::ScopedLockType sl (templLock);
        templShared = t; templPending = t; templPendingSet = true;
    }
}

juce::AudioProcessorEditor* KMDrummasterProcessor::createEditor() { return new KMDrummasterEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KMDrummasterProcessor(); }
