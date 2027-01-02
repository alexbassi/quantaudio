// Onset detection (SuperFlux, Böck & Widmer 2013), affinamento sul transiente e stima del tempo.
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace qa {
namespace {
constexpr double kPi = 3.14159265358979323846;

void fft (std::vector<std::complex<float>>& a)   // radix-2, dimensione potenza di 2
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = (float) (-2.0 * kPi / (double) len);
        const std::complex<float> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w (1.0f, 0.0f);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

std::vector<float> toMono (const Audio& a)
{
    std::vector<float> m ((size_t) a.length(), 0.0f);
    for (const auto& c : a.ch)
        for (size_t i = 0; i < m.size(); ++i) m[i] += c[i] / (float) a.ch.size();
    return m;
}

// Porta il punto sull'inizio fisico dell'attacco (precisione al campione).
long refine (const std::vector<float>& x, long centre, double sr)
{
    const long n = (long) x.size();
    const long lo = std::max (0L, centre - (long) (0.025 * sr));
    const long hi = std::min (n, centre + (long) (0.025 * sr));
    if (hi <= lo) return std::clamp (centre, 0L, std::max (0L, n - 1));
    float peak = 0, floorLevel = 0;
    for (long i = lo; i < hi; ++i) peak = std::max (peak, std::abs (x[(size_t) i]));
    if (lo > 0)
        for (long i = std::max (0L, lo - (long) (0.005 * sr)); i < lo; ++i)
            floorLevel = std::max (floorLevel, std::abs (x[(size_t) i]));
    const float threshold = floorLevel + 0.2f * (peak - floorLevel);
    if (peak > floorLevel)
        for (long i = lo; i < hi; ++i)
            if (std::abs (x[(size_t) i]) > threshold) return i;
    return std::clamp (centre, 0L, n - 1);
}
} // namespace

Onsets computeOnsets (const Audio& a, const Settings& settings)
{
    Onsets out;
    const size_t N = a.sampleRate > 64000 ? 2048 : 1024, hop = N / 4, bins = N / 2;
    out.envRate = a.sampleRate / (double) hop;
    const auto x = toMono (a);
    if (x.size() < N) return out;

    std::vector<float> window (N);
    for (size_t i = 0; i < N; ++i) window[i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) N));

    const size_t frames = x.size() / hop + 1;
    std::vector<std::vector<float>> history (3, std::vector<float> (bins, 0.0f));
    std::vector<std::complex<float>> buf (N);
    out.envelope.assign (frames, 0.0f);

    for (size_t f = 0; f < frames; ++f) {
        for (size_t i = 0; i < N; ++i) {         // frame centrato in f*hop
            const long p = (long) (f * hop + i) - (long) (N / 2);
            buf[i] = (p >= 0 && p < (long) x.size()) ? x[(size_t) p] * window[i] : 0.0f;
        }
        fft (buf);
        auto& cur = history[f % 3];
        for (size_t k = 0; k < bins; ++k)
            cur[k] = std::log10 (1.0f + 1000.0f * std::abs (buf[k]) / (float) (N / 4));

        const auto& prev = history[(f + 1) % 3];  // frame f-2
        // Media per banda (sub-bass, bassi, medi, alti): pesi configurabili
        float flux[4] = { 0, 0, 0, 0 };
        int count[4] = { 0, 0, 0, 0 };
        for (size_t k = 0; k < bins; ++k) {
            // Il filtro di massimo sopprime i falsi onset dovuti a vibrato e glissandi.
            float ref = prev[k];
            if (k > 0) ref = std::max (ref, prev[k - 1]);
            if (k + 1 < bins) ref = std::max (ref, prev[k + 1]);
            const double hz = (double) k * a.sampleRate / (double) N;
            const int band = hz < 100.0 ? 0 : hz < 200.0 ? 1 : hz < 4000.0 ? 2 : 3;
            flux[band] += std::max (0.0f, cur[k] - ref);
            ++count[band];
        }
        // Usa i pesi configurabili dalle Settings
        out.envelope[f] = (float) settings.bandWeightSub * flux[0] / (float) std::max (1, count[0])
                        + (float) settings.bandWeightLow * flux[1] / (float) std::max (1, count[1])
                        + (float) settings.bandWeightMid * flux[2] / (float) std::max (1, count[2])
                        + (float) settings.bandWeightHigh * flux[3] / (float) std::max (1, count[3]);
    }
    return out;
}

std::vector<SnapPoint> pickSnapPoints (const Audio& a, const Onsets& o, double sensitivity)
{
    std::vector<SnapPoint> result;
    const auto& e = o.envelope;
    if (e.empty()) return result;
    const float top = *std::max_element (e.begin(), e.end());
    if (top <= 1.0e-3f) return result;

    const long n = (long) e.size();
    const long nearW = std::max (1L, (long) (0.03 * o.envRate));
    const long meanW = (long) (0.15 * o.envRate);
    const long minGap = (long) (0.06 * a.sampleRate);
    const float delta = top * (float) (0.30 - 0.28 * std::clamp (sensitivity, 0.0, 1.0));
    const auto x = toMono (a);
    const long hop = (long) std::llround (a.sampleRate / o.envRate);

    for (long i = 0; i < n; ++i) {
        const float v = e[(size_t) i];
        bool isPeak = true;
        for (long j = std::max (0L, i - nearW); j <= std::min (n - 1, i + nearW) && isPeak; ++j)
            if (e[(size_t) j] > v || (e[(size_t) j] == v && j < i)) isPeak = false;
        if (! isPeak) continue;
        double sum = 0; long count = 0;
        for (long j = std::max (0L, i - meanW); j <= std::min (n - 1, i + meanW); ++j) { sum += e[(size_t) j]; ++count; }
        if (v < (float) (sum / (double) count) + delta) continue;

        const SnapPoint p { refine (x, i * hop, a.sampleRate), v / top };
        if (! result.empty() && p.sample - result.back().sample < minGap) {
            if (p.strength > result.back().strength) result.back() = p;
        } else result.push_back (p);
    }
    return result;
}

double estimateGridOffset (const std::vector<SnapPoint>& pts, double bpm, double sr)
{
    if (pts.empty() || bpm <= 0) return 0.0;
    const double period = sr * 60.0 / bpm;
    std::complex<double> z (0, 0);
    for (const auto& p : pts)
        z += std::polar ((double) p.strength * p.strength, 2.0 * kPi * (double) p.sample / period);
    return std::arg (z) / (2.0 * kPi) * period;
}

double alignGridToFirstSnap (const std::vector<SnapPoint>& pts, double bpm, double sr, double currentOffset)
{
    if (pts.empty() || bpm <= 0) return currentOffset;
    const double period = sr * 60.0 / bpm;
    const long long cell = std::llround (((double) pts[0].sample - currentOffset) / period);
    const double grid = currentOffset + (double) cell * period;
    // Ricalcola l'offset affinché questa griglia coincida esattamente col primo snap point
    return (double) pts[0].sample - grid;
}

Tempo estimateTempo (const Onsets& o, const std::vector<SnapPoint>& pts, double sr)
{
    Tempo best;
    if (o.envelope.size() < 16) return best;
    // Lisciatura gaussiana (~25 ms): rende l'autocorrelazione tollerante agli errori di esecuzione.
    const long n = (long) o.envelope.size();
    const double sigma = 0.025 * o.envRate;
    const long half = (long) (3.0 * sigma) + 1;
    std::vector<float> e ((size_t) n, 0.0f);
    for (long i = 0; i < n; ++i)
        for (long d = -half; d <= half; ++d)
            if (i + d >= 0 && i + d < n)
                e[(size_t) i] += o.envelope[(size_t) (i + d)] * (float) std::exp (-0.5 * (double) (d * d) / (sigma * sigma));
    double mean = 0;
    for (float v : e) mean += v;
    mean /= (double) e.size();

    const long maxLag = std::min ((long) e.size() - 1, (long) (o.envRate * 4.0 + 2));
    std::vector<double> ac ((size_t) maxLag + 1, 0.0);
    for (long lag = 1; lag <= maxLag; ++lag) {
        double s = 0;
        for (size_t i = (size_t) lag; i < e.size(); ++i) s += (e[i] - mean) * (e[i - (size_t) lag] - mean);
        ac[(size_t) lag] = s / (double) (e.size() - (size_t) lag);
    }
    auto at = [&] (double lag) {
        const long i = (long) lag;
        if (i < 1 || i + 1 > maxLag) return 0.0;
        const double f = lag - (double) i;
        return ac[(size_t) i] * (1 - f) + ac[(size_t) i + 1] * f;
    };

    double bestScore = 0, coarse = 0;
    for (double bpm = 60.0; bpm <= 200.0; bpm += 0.25) {
        const double lag = o.envRate * 60.0 / bpm;
        const double octaves = std::log2 (bpm / 120.0);
        const double score = (at (lag) + 0.5 * at (2 * lag) + 0.25 * at (4 * lag)) * std::exp (-0.5 * octaves * octaves);
        if (score > bestScore) { bestScore = score; coarse = bpm; }
    }
    if (coarse <= 0) return best;

    // Affinamento: coerenza di fase degli snap point sulla griglia di ottavi.
    best.bpm = coarse;
    for (double bpm = coarse * 0.98; bpm <= coarse * 1.02; bpm += 0.02) {
        const double period = sr * 30.0 / bpm;
        std::complex<double> z (0, 0);
        double total = 0;
        for (const auto& p : pts) {
            z += std::polar ((double) p.strength, 2.0 * kPi * (double) p.sample / period);
            total += p.strength;
        }
        const double r = total > 0 ? std::abs (z) / total : 0.0;
        if (r > best.confidence) { best.confidence = r; best.bpm = bpm; }
    }
    best.bpm = std::round (best.bpm * 10.0) / 10.0;
    return best;
}

} // namespace qa
