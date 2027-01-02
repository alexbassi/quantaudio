// Motore DSP di Quantaudio: C++17 puro, senza dipendenze da JUCE.
#pragma once
#include <cstddef>
#include <vector>

namespace qa {

struct Audio {
    std::vector<std::vector<float>> ch;
    double sampleRate = 44100.0;
    long length() const { return ch.empty() ? 0 : (long) ch[0].size(); }
};

struct SnapPoint { long sample; float strength; };   // strength 0..1

struct Onsets {
    std::vector<float> envelope;    // SuperFlux
    double envRate = 0.0;           // frame al secondo
};

struct Tempo { double bpm = 0.0; double confidence = 0.0; };

enum class JoinMode { Slice, Elastic };

struct Settings {
    double bpm = 120.0;
    int stepsPerBeat = 4;           // 1=1/4, 2=1/8, 4=1/16, 3=1/8T, 6=1/16T
    double gridOffset = 0.0;        // campioni: posizione di un battito
    double strength = 1.0;          // 0..1
    bool fillGaps = true;
    double crossfadeMs = 8.0;
    double prerollMs = 8.0;         // margine prima del transiente
    JoinMode mode = JoinMode::Slice;
    // Pesi bande per onset detection (sub-bass, bassi, medi, alti)
    double bandWeightSub = 3.0;    // <100Hz
    double bandWeightLow = 2.5;    // 100-200Hz
    double bandWeightMid = 1.0;    // 200-4000Hz
    double bandWeightHigh = 0.5;   // >4000Hz
};

struct Segment {
    long srcStart, srcEnd;          // [start, end) nell'originale
    long dstStart;                  // nuova posizione dell'inizio
    long onsetSrc, onsetDst;        // -1 per la testa prima del primo snap point
};

Onsets computeOnsets (const Audio&, const Settings& settings);
std::vector<SnapPoint> pickSnapPoints (const Audio&, const Onsets&, double sensitivity);
Tempo estimateTempo (const Onsets&, const std::vector<SnapPoint>&, double sampleRate);
double estimateGridOffset (const std::vector<SnapPoint>&, double bpm, double sampleRate);
double alignGridToFirstSnap (const std::vector<SnapPoint>&, double bpm, double sampleRate, double currentOffset);
std::vector<Segment> planSegments (long length, const std::vector<SnapPoint>&, double sampleRate, const Settings&);
Audio render (const Audio&, const std::vector<Segment>&, const Settings&);

} // namespace qa
