# KieseMusic Drummaster

Drum-Bus-Plugin (VST3) von KieseMusic: eine Instanz auf der Stereo-Drum-Summe. Intern wird die Summe in 6 Stems getrennt (Kick, Snare, Toms, HiHat, Overheads, Room), die einzeln geregelt werden können, bevor alles gemeinsam durch die Adaptive Drum Dynamics Engine läuft.

## Stand: v0.2

| Bereich | Inhalt |
| --- | --- |
| STEM ENGINE (FAST) | STFT-Trennung in 6 Stems, Masken summieren sich exakt zu 1 (Null-Test −143 dB). LEARN lernt Kick/Snare/HiHat-Spektren des Songs. Hit-LEDs, Pegel, Solo, Mute |
| MODERN | Layert die KieseMusic-Samples (13 Velocity-Layer) auf Kick und Snare: Velocity-Erkennung, Phasenausrichtung per Kreuzkorrelation inkl. Polarität, lautheitsgleiche Überblendung |
| DRUM ENGINE | COMPRESS, PUNCH, GLUE, DENSITY, ATTACK/RELEASE (AUTO), CHARACTER (Clean/VCA/FET/Tube/Tape/Crush), DRIVE, MIX; Transient Protect, Cymbal Protect (über die Stems), Anti-Pumping, Adaptive SC, Stereo Lock |
| TONE / LOW-END | Tone, Low/High Shelf, SUB, TIGHT, FREQ |
| PEAK | übersampelter Soft-Clipper, Lookahead-Limiter, Output, Auto-Gain |

Latenz ca. 140 ms (Stem-Trennung mit Lookahead) – wird vom Host automatisch ausgeglichen.

## Tests

```
g++ -O2 -std=c++17 tests/dsp_test.cpp -o dsp_test && ./dsp_test [drums.f32 ...]
g++ -O2 -std=c++17 tests/stem_test.cpp -o stem_test && ./stem_test kick.f32 snare.f32
g++ -O2 -std=c++17 tests/modern_test.cpp -o modern_test && ./modern_test
```

## Plan

1. Grundgerüst + Summen-Kette ✔
2. FAST-Trennung, LEARN, Hit-LEDs, Solo/Mute, Level ✔
3. Kanalzüge pro Stem (Gate, Transient, EQ, Kompressor, Pan/Width, Bleed)
4. Sample-Enhance / MODERN ✔ (Kick, Snare)
5. GUI-Feinschliff
6. HQ-Modus (KI-Trennung)
