// Quantizzazione degli snap point, segmentazione e ricomposizione.
#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace qa {
namespace {
constexpr double kHalfPi = 1.57079632679489661923;
inline float fadeIn (long n, long len)  { return len <= 0 ? 1.0f : (float) std::sin (kHalfPi * std::clamp ((n + 0.5) / (double) len, 0.0, 1.0)); }
inline float fadeOut (long n, long len) { return len <= 0 ? 1.0f : (float) std::cos (kHalfPi * std::clamp ((n + 0.5) / (double) len, 0.0, 1.0)); }

// Riflette avanti e indietro un indice dentro [lo, hi).
long reflect (long i, long lo, long hi)
{
    const long n = hi - lo;
    if (n <= 1) return lo;
    long m = (i - lo) % (2 * n);
    if (m < 0) m += 2 * n;
    return lo + (m < n ? m : 2 * n - 1 - m);
}

void add (Audio& out, size_t c, long pos, float v)
{
    if (pos >= 0 && pos < out.length()) out.ch[c][(size_t) pos] += v;
}

// WSOLA: time-stretch senza cambiare l'intonazione. L'offset è comune ai canali.
std::vector<std::vector<float>> wsola (const Audio& a, long start, long len, long outLen)
{
    const size_t chans = a.ch.size();
    std::vector<std::vector<float>> y (chans, std::vector<float> ((size_t) outLen, 0.0f));
    if (outLen <= 0 || len <= 0) return y;
    long win = std::min<long> ((long) (0.04 * a.sampleRate), std::min (len, outLen)) & ~1L;
    if (win < 64 || std::abs (outLen - len) < 2) {
        for (size_t c = 0; c < chans; ++c)
            for (long i = 0; i < outLen; ++i)
                y[c][(size_t) i] = a.ch[c][(size_t) (start + reflect (i, 0, len))];
        return y;
    }
    const long hop = win / 2, search = win / 4;
    auto mono = [&] (long i) { float s = 0; for (const auto& c : a.ch) s += c[(size_t) i]; return s; };
    std::vector<float> norm ((size_t) outLen, 0.0f);
    long prev = start;
    for (long o = 0; o < outLen; o += hop) {
        long ideal = start + (long) ((double) o * (double) (len - win) / (double) std::max (1L, outLen - win));
        ideal = std::clamp (ideal, start, start + len - win);
        long chosen = ideal;
        if (o > 0) {
            const long target = std::min (prev + hop, start + len - hop);
            double bestCorr = -1e30;
            for (long d = -search; d <= search; d += 2) {
                const long cand = ideal + d;
                if (cand < start || cand > start + len - win) continue;
                double corr = 0, energy = 1e-9;
                for (long i = 0; i < hop; i += 4) {
                    const double s = mono (cand + i);
                    corr += s * mono (target + i);
                    energy += s * s;
                }
                corr /= std::sqrt (energy);
                if (corr > bestCorr) { bestCorr = corr; chosen = cand; }
            }
        }
        for (long i = 0; i < win && o + i < outLen; ++i) {
            const float w = (float) std::pow (std::sin (2.0 * kHalfPi * (i + 0.5) / (double) win), 2.0);
            norm[(size_t) (o + i)] += w;
            for (size_t c = 0; c < chans; ++c) y[c][(size_t) (o + i)] += w * a.ch[c][(size_t) (chosen + i)];
        }
        prev = chosen;
    }
    for (auto& c : y)
        for (long i = 0; i < outLen; ++i)
            if (norm[(size_t) i] > 1e-6f) c[(size_t) i] /= norm[(size_t) i];
    return y;
}

void renderElastic (const Audio& in, const std::vector<Segment>& seg, const Settings& s, Audio& out)
{
    const long joint = (long) (0.004 * in.sampleRate);
    const long attack = (long) ((s.prerollMs + 30.0) * 0.001 * in.sampleRate);
    for (size_t k = 0; k < seg.size(); ++k) {
        const auto& g = seg[k];
        const long srcLen = g.srcEnd - g.srcStart;
        const bool last = k + 1 == seg.size();
        const long dstLen = last ? srcLen : seg[k + 1].dstStart - g.dstStart;
        const long keep = std::max (0L, std::min ({ g.onsetSrc < 0 ? 0L : attack, srcLen, dstLen }));
        auto rest = wsola (in, g.srcStart + keep, srcLen - keep, dstLen - keep);
        for (size_t c = 0; c < in.ch.size(); ++c) {
            const auto& x = in.ch[c];
            auto& r = rest[c];
            // La coda converge sull'originale: la giunzione con il segmento successivo è continua.
            const long f = std::min ({ joint, (long) r.size(), srcLen - keep });
            for (long i = 0; i < f; ++i) {
                const float t = (float) (i + 1) / (float) f;
                float& v = r[r.size() - (size_t) f + (size_t) i];
                v = v * (1 - t) + x[(size_t) (g.srcEnd - f + i)] * t;
            }
            for (long i = 0; i < keep; ++i) add (out, c, g.dstStart + i, x[(size_t) (g.srcStart + i)]);
            for (long i = 0; i < (long) r.size(); ++i) add (out, c, g.dstStart + keep + i, r[(size_t) i]);
        }
    }
}
} // namespace

std::vector<Segment> planSegments (long length, const std::vector<SnapPoint>& points, double sr, const Settings& s)
{
    std::vector<Segment> out;
    if (length <= 0) return out;
    const double step = sr * 60.0 / std::max (1.0, s.bpm) / std::max (1, s.stepsPerBeat);

    struct Hit { long src, dst; long long cell; float strength; };
    std::vector<Hit> hits;
    for (const auto& p : points) {
        if (p.sample < 0 || p.sample >= length) continue;
        const long long cell = std::llround (((double) p.sample - s.gridOffset) / step);
        const double grid = s.gridOffset + (double) cell * step;
        const long dst = std::lround ((double) p.sample + s.strength * (grid - (double) p.sample));
        const Hit h { p.sample, dst, cell, p.strength };
        // Due punti sulla stessa cella: comanda il più forte, l'altro resta nel suo segmento.
        if (! hits.empty() && hits.back().cell == cell) {
            if (h.strength > hits.back().strength) hits.back() = h;
        } else hits.push_back (h);
    }

    const long pre = (long) (s.prerollMs * 0.001 * sr);
    if (hits.empty()) { out.push_back ({ 0, length, 0, -1, -1 }); return out; }
    auto cut = [&] (const Hit& h) { return std::max (0L, h.src - pre); };

    if (cut (hits[0]) > 0) out.push_back ({ 0, cut (hits[0]), 0, -1, -1 });
    for (size_t i = 0; i < hits.size(); ++i) {
        const long a = cut (hits[i]);
        const long b = i + 1 < hits.size() ? cut (hits[i + 1]) : length;
        if (b > a) out.push_back ({ a, b, a + hits[i].dst - hits[i].src, hits[i].src, hits[i].dst });
    }
    return out;
}

Audio render (const Audio& in, const std::vector<Segment>& seg, const Settings& s)
{
    Audio out;
    out.sampleRate = in.sampleRate;
    long outLen = in.length();
    for (const auto& g : seg) outLen = std::max (outLen, g.dstStart + g.srcEnd - g.srcStart);
    out.ch.assign (in.ch.size(), std::vector<float> ((size_t) outLen, 0.0f));
    if (s.mode == JoinMode::Elastic) { renderElastic (in, seg, s, out); return out; }

    const double sr = in.sampleRate;
    const long xfade = std::max (1L, (long) (s.crossfadeMs * 0.001 * sr));
    const long minFade = std::min (xfade, (long) (0.002 * sr));
    const long shortFade = (long) (0.003 * sr);
    const long guard = (long) (0.04 * sr);       // esclude l'attacco dal riempimento

    struct Env { long in = 0, outAt = -1, outLen = 0, len = 0; };
    std::vector<Env> env (seg.size());
    for (size_t k = 0; k < seg.size(); ++k) env[k].len = seg[k].srcEnd - seg[k].srcStart;

    for (size_t k = 0; k + 1 < seg.size(); ++k) {
        const auto& a = seg[k];
        const auto& b = seg[k + 1];
        const long end = a.dstStart + (a.srcEnd - a.srcStart);
        const long gap = b.dstStart - end;
        if (gap == 0 && a.dstStart - a.srcStart == b.dstStart - b.srcStart) continue;   // contigui

        if (gap <= 0) {                           // sovrapposizione: fade-out / fade-in
            const long f = std::clamp (-gap, minFade, xfade);
            env[k].outAt = b.dstStart - a.dstStart;
            env[k].outLen = f;
            env[k].len = std::min (env[k].outAt + f, in.length() - a.srcStart);
            env[k + 1].in = f;
        } else if (s.fillGaps) {                  // vuoto: mix dei campioni adiacenti
            const long hi = a.srcEnd;
            const long lo = std::max (a.srcStart, std::min (a.srcStart + guard, hi - std::max (1L, (hi - a.srcStart) / 3)));
            for (long n = 0; n < gap; ++n) {
                const float wa = fadeOut (n, gap), wb = fadeIn (n, gap);
                const long ia = reflect (hi + n, lo, hi);        // prosegue la coda precedente
                const long ib = reflect (hi - gap + n, lo, hi);  // conduce all'inizio successivo
                for (size_t c = 0; c < in.ch.size(); ++c)
                    add (out, c, end + n, wa * in.ch[c][(size_t) ia] + wb * in.ch[c][(size_t) ib]);
            }
        } else {                                  // vuoto lasciato in silenzio, senza click
            const long f = std::min (shortFade, env[k].len);
            env[k].outAt = env[k].len - f;
            env[k].outLen = f;
            env[k + 1].in = shortFade;
        }
    }

    for (size_t k = 0; k < seg.size(); ++k) {
        const auto& g = seg[k];
        const auto& e = env[k];
        for (long n = 0; n < e.len; ++n) {
            float gain = 1.0f;
            if (n < e.in) gain *= fadeIn (n, e.in);
            if (e.outAt >= 0 && n >= e.outAt) gain *= fadeOut (n - e.outAt, e.outLen);
            for (size_t c = 0; c < in.ch.size(); ++c)
                add (out, c, g.dstStart + n, gain * in.ch[c][(size_t) (g.srcStart + n)]);
        }
    }
    return out;
}

} // namespace qa
