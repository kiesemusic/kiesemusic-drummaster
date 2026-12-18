// KieseMusic Drummaster – Werks-Presets (von Plugin und Tests gemeinsam genutzt)
#pragma once
#include "DMBus.h"

namespace dm
{
struct Preset { const char* name; BusParams p; };

inline const std::array<Preset, 4>& factoryPresets()
{
    static const std::array<Preset, 4> list = [] {
        std::array<Preset, 4> a {};
        a[0].name = "Neutral";                     // alles aus: bitgenau durch

        a[1].name = "Rock";
        a[1].p.punch = 0.35; a[1].p.tone = 0.10; a[1].p.lowShelfDb = 1.5; a[1].p.highShelfDb = 1.5;
        a[1].p.tight = 0.25; a[1].p.glue = 0.35; a[1].p.glueAttMs = 10; a[1].p.glueRelMs = 250; a[1].p.glueRatio = 4;
        a[1].p.parDrive = 0.5; a[1].p.parMix = 0.15;

        a[2].name = "Metal";
        a[2].p.punch = 0.55; a[2].p.tone = 0.25; a[2].p.lowShelfDb = 1.0; a[2].p.highShelfDb = 2.5;
        a[2].p.sub = 0.15; a[2].p.tight = 0.55; a[2].p.lowFreq = 55;
        a[2].p.glue = 0.45; a[2].p.glueAttMs = 3; a[2].p.glueRelMs = 150; a[2].p.glueRatio = 4;
        a[2].p.parDrive = 0.75; a[2].p.parMix = 0.25; a[2].p.smash = 0.20;

        a[3].name = "Pop";
        a[3].p.punch = 0.25; a[3].p.tone = 0.15; a[3].p.lowShelfDb = 2.0; a[3].p.highShelfDb = 2.0;
        a[3].p.sub = 0.20; a[3].p.lowFreq = 50; a[3].p.tight = 0.15;
        a[3].p.glue = 0.30; a[3].p.glueAttMs = 30; a[3].p.glueRelMs = 400; a[3].p.glueRatio = 2;
        a[3].p.parDrive = 0.4; a[3].p.parMix = 0.10;
        return a;
    }();
    return list;
}
} // namespace dm
