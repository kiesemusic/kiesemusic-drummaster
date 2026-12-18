// KieseMusic Drummaster – Werks-Presets (von Plugin und Tests gemeinsam genutzt)
#pragma once
#include "DMChain.h"

namespace dm
{
struct Preset { const char* name; ChainParams p; };

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> list = [] {
        std::vector<Preset> v;
        auto add = [&] (const char* name, auto fn) { Preset p; p.name = name; fn (p.p); v.push_back (p); };

        add ("Neutral", [] (ChainParams&) {});                                  // alles aus: Eingang = Ausgang

        add ("Natural Glue", [] (ChainParams& p) {                              // 1–2 dB, kaum hörbar, hält zusammen
            p.eng.compress = 0.25; p.eng.punch = 0.6; p.eng.glue = 0.7; p.eng.density = 0.1; p.eng.mix = 1.0; });

        add ("Rock", [] (ChainParams& p) {
            p.eng.compress = 0.5; p.eng.punch = 0.65; p.eng.glue = 0.55; p.eng.density = 0.3;
            p.eng.character = chVCA; p.eng.drive = 0.35; p.eng.mix = 0.85;
            p.tone = 0.1; p.lowShelfDb = 1.0; p.highShelfDb = 1.5; p.tight = 0.25; p.clipDb = 1.5; });

        add ("Metal", [] (ChainParams& p) {
            p.eng.compress = 0.65; p.eng.punch = 0.75; p.eng.glue = 0.7; p.eng.density = 0.45;
            p.eng.character = chFET; p.eng.drive = 0.4; p.eng.mix = 0.8;
            p.tone = 0.2; p.highShelfDb = 2.0; p.tight = 0.5; p.sub = 0.1; p.lowFreq = 55; p.clipDb = 2.5; });

        add ("Pop", [] (ChainParams& p) {
            p.eng.compress = 0.4; p.eng.punch = 0.5; p.eng.glue = 0.65; p.eng.density = 0.35;
            p.eng.character = chTape; p.eng.drive = 0.3; p.eng.mix = 0.9;
            p.tone = 0.1; p.lowShelfDb = 1.5; p.highShelfDb = 1.5; p.sub = 0.15; p.lowFreq = 50; p.clipDb = 1.0; });

        add ("Big Room", [] (ChainParams& p) {                                   // explosiver, dichter Raum (Parallel)
            p.eng.compress = 0.9; p.eng.punch = 0.3; p.eng.glue = 0.4; p.eng.density = 0.7;
            p.eng.character = chCrush; p.eng.drive = 0.35; p.eng.mix = 0.35; p.stemDb[kRoom] = 2.0; p.clipDb = 1.5; });

        add ("Modern Rock", [] (ChainParams& p) {                                // mit Sample-Layering
            p.eng.compress = 0.5; p.eng.punch = 0.7; p.eng.glue = 0.6; p.eng.density = 0.3;
            p.eng.character = chVCA; p.eng.drive = 0.3; p.eng.mix = 0.85;
            p.modern = 0.5; p.highShelfDb = 1.5; p.tight = 0.3; p.clipDb = 1.5; });
        return v;
    }();
    return list;
}
} // namespace dm
