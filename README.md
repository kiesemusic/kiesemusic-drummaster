# KieseMusic Drummaster

Drum-Bus-Plugin (VST3) von KieseMusic: eine Instanz auf der Drum-Summe, die die Summe flexibel bearbeitet und – ab Phase 2 – intern Kick, Snare, Toms, HiHat, Overheads und Room erkennt, damit jeder Stem einzeln bearbeitet werden kann.

## Stand: Phase 1 – Summen-Kette

| Bereich | Regler |
| --- | --- |
| PUNCH | Ein Makro für Anschlag, Glue, Parallel und ab ca. 70 % SMASH. 0 % = neutral |
| TONE | TONE (dunkel ↔ hell), Low Shelf 90 Hz, High Shelf 10 kHz |
| LOW-END | SUB (Unterton eine Oktave tiefer), TIGHT (strafft den Bass), FREQ |
| GLUE | Amount, Ratio 2/4/10, Attack, Release, Sidechain-Hochpass |
| PARALLEL | Drive, Mix (New-York-Kompression) |
| SMASH | Extremer Brickwall-Zweig mit Verzerrung, 2x Oversampling |
| LIMITER | An/Aus, Ceiling, Output |
| Top-Leiste | Presets (Neutral, Rock, Metal, Pop), A/B-Vergleich, Auto-Gain |

Grundsatz: Stehen alle Regler auf neutral, ist der Ausgang bitgenau der Eingang (nur um 103 Samples bei 48 kHz verzögert; die Latenz wird dem Host gemeldet).

## Bauen

GitHub Actions baut bei jedem Push automatisch die Windows-VST3 (`.github/workflows/build.yml`). Download: Actions → letzter Lauf → Artifacts.

Lokal: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Tests

```
g++ -O2 -std=c++17 tests/dsp_test.cpp -o dsp_test && ./dsp_test [drums.f32 ...]
```

Prüft das Oversampling, den Null-Test, alle Presets und Extremwerte (keine NaNs, Ceiling wird eingehalten). Eigene Drum-Summen als rohe Float32-Stereo-Datei (48 kHz) übergeben: `ffmpeg -i drums.wav -f f32le -ac 2 -ar 48000 drums.f32`.

## Plan

1. Grundgerüst + Summen-Kette ✔
2. FAST-Trennung (DSP), Learn-Button, Hit-LEDs, Solo/Mute, Level
3. Kanalzüge pro Stem (Gate, Transient, EQ, Kompressor, Pan/Width, Bleed)
4. Sample-Enhance (Kick, Snare)
5. GUI-Feinschliff
6. HQ-Modus (KI-Trennung)
