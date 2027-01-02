#include "../Source/dsp/Engine.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(c) do { if (! (c)) { ++failures; std::printf ("FALLITO riga %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    const double sr = 44100, bpm = 100, beat = sr * 60 / bpm;
    qa::Audio a;
    a.sampleRate = sr;
    a.ch.assign (2, std::vector<float> ((size_t) (beat * 34), 0.0f));
    std::srand (7);
    const int hits = 32;
    for (int i = 0; i < hits; ++i) {   // percussioni con errore casuale fino a +-30 ms
        const long pos = (long) (beat * (i + 1) + ((std::rand() % 61) - 30) * 0.001 * sr);
        for (long n = 0; n < 6000; ++n)
            for (auto& c : a.ch)
                c[(size_t) (pos + n)] += (float) (std::exp (-n / 900.0) * (0.7 * std::sin (n * 0.012) + 0.2 * (std::rand() / (double) RAND_MAX - 0.5)));
    }
    const auto on = qa::computeOnsets (a, qa::Settings{});
    const auto pts = qa::pickSnapPoints (a, on, 0.5);
    const auto tempo = qa::estimateTempo (on, pts, sr);
    std::printf ("snap point: %zu, BPM stimati: %.1f (coerenza %.2f)\n", pts.size(), tempo.bpm, tempo.confidence);
    CHECK (pts.size() == hits);
    CHECK (std::abs (tempo.bpm - bpm) < 1.0);

    for (auto mode : { qa::JoinMode::Slice, qa::JoinMode::Elastic }) {
        for (bool fill : { true, false }) {
            qa::Settings s;
            s.bpm = bpm; s.stepsPerBeat = 1; s.fillGaps = fill; s.mode = mode;
            const auto seg = qa::planSegments (a.length(), pts, sr, s);
            const auto out = qa::render (a, seg, s);
            const auto after = qa::pickSnapPoints (out, qa::computeOnsets (out, qa::Settings{}), 0.5);
            double worst = 0;
            for (const auto& p : after)
                worst = std::max (worst, std::abs (p.sample - std::round (p.sample / beat) * beat) / sr * 1000);
            float peak = 0;
            for (float v : out.ch[0]) { CHECK (std::isfinite (v)); peak = std::max (peak, std::abs (v)); }
            std::printf ("%s fill=%d: punti %zu, errore massimo %.2f ms, picco %.2f\n",
                         mode == qa::JoinMode::Slice ? "slice  " : "elastic", fill, after.size(), worst, peak);
            CHECK (after.size() == pts.size());
            CHECK (worst < 4.0);
            CHECK (peak < 1.2f);
        }
    }
    {   // cassa sul battito e hi-hat in levare: devono emergere entrambi
        qa::Audio m;
        m.sampleRate = sr;
        m.ch.assign (1, std::vector<float> ((size_t) (beat * 14), 0.0f));
        for (int i = 0; i < 24; ++i) {
            const long pos = (long) (beat * (1 + i * 0.5)) + std::rand() % 1300;
            for (long n = 0; n < 9000; ++n)
                m.ch[0][(size_t) (pos + n)] += (float) (std::exp (-n / 1500.0)
                    * (i % 2 == 0 ? 0.85 * std::sin (n * 0.011) : 0.45 * (2.0 * std::rand() / RAND_MAX - 1)));
        }
        const auto found = qa::pickSnapPoints (m, qa::computeOnsets (m, qa::Settings{}), 0.5);
        std::printf ("cassa + hi-hat: %zu punti su 24\n", found.size());
        CHECK (found.size() == 24);
    }
    qa::Settings zero;   // intensità 0: l'audio deve restare identico
    zero.strength = 0;
    const auto same = qa::render (a, qa::planSegments (a.length(), pts, sr, zero), zero);
    float diff = 0;
    for (size_t i = 0; i < a.ch[0].size(); ++i) diff = std::max (diff, std::abs (same.ch[0][i] - a.ch[0][i]));
    CHECK (diff < 1e-6f);
    qa::Audio empty;
    CHECK (qa::render (empty, qa::planSegments (0, {}, sr, zero), zero).length() == 0);
    std::printf (failures ? "%d errori\n" : "tutti i test superati\n", failures);
    return failures != 0;
}
