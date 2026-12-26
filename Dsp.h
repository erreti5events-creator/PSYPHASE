// PsyPhase - motore audio (C++ puro, nessuna dipendenza da JUCE)
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace psy
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kRangeMs = 12.0;          // corsa del ritardo: +/- 12 ms (= latenza dichiarata all'host)

enum Lane { KICK = 0, BASS = 1, SUB = 2, NLANES = 3 };

enum LaneParam
{
    pGain = 0, pPol, pDelay, pPhase, pPFreq, pHP, pLP, pLowG, pLowF,
    pDepth, pLen, pFade, pSt1, pSt2, pSt3, pSt4, pMute, pSolo, NLP
};

struct LaneVals
{
    std::array<float, NLP> v {};
    LaneVals()
    {
        v[pPFreq] = 50.0f; v[pHP] = 20.0f; v[pLP] = 20000.0f; v[pLowF] = 55.0f;
        v[pLen] = 100.0f; v[pFade] = 10.0f;
    }
    float  operator[] (int i) const { return v[(size_t) i]; }
    float& operator[] (int i)       { return v[(size_t) i]; }
};

inline int latencyFor (double sr) { return (int) std::ceil (kRangeMs * 0.001 * sr); }
inline double db2g (double db)    { return std::pow (10.0, db / 20.0); }
inline double g2db (double g)     { return 20.0 * std::log10 (std::max (g, 1.0e-9)); }
inline double raised (double x)   { x = std::clamp (x, 0.0, 1.0); return 0.5 - 0.5 * std::cos (kPi * x); }

//==============================================================================
struct Svf                                  // filtro a stato variabile TPT
{
    double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double f, double q, double sr)
    {
        g = std::tan (kPi * std::clamp (f, 5.0, 0.49 * sr) / sr);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick (double v0, double& lp, double& bp)
    {
        const double v3 = v0 - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
        lp = v2; bp = v1;
    }
    inline double low  (double x) { double l, b; tick (x, l, b); return l; }
    inline double high (double x) { double l, b; tick (x, l, b); return x - k * b - l; }
    void reset() { ic1 = ic2 = 0; }
};

struct Bell
{
    Svf s; double m1 = 0;
    void set (double f, double q, double dB, double sr)
    {
        const double A = std::pow (10.0, dB / 40.0);
        s.set (f, q * A, sr);
        m1 = s.k * (A * A - 1.0);
    }
    inline double tick (double x) { double l, b; s.tick (x, l, b); return x + m1 * b; }
    void reset() { s.reset(); }
};

// Rotatore di fase: due all-pass del primo ordine in cascata.
// theta (0..360 gradi) e' il ritardo di fase ESATTO alla frequenza f; 0 e 360 coincidono.
struct PhaseRot
{
    double a = 0, x1[2] {}, y1[2] {};
    bool on = false;
    void set (double thetaDeg, double f, double sr)
    {
        on = thetaDeg > 0.05 && thetaDeg < 359.95;
        if (! on) return;
        const double t = std::tan (thetaDeg * kPi / 180.0 * 0.25);
        const double g = std::tan (kPi * f / sr) / t;
        a = (g - 1.0) / (g + 1.0);
    }
    inline double tick (double x)
    {
        for (int i = 0; i < 2; ++i)
        {
            const double y = a * (x - y1[i]) + x1[i];
            x1[i] = x; y1[i] = y; x = y;
        }
        return x;
    }
    inline void idle (double x) { x1[0] = x1[1] = y1[0] = y1[1] = x; }
    void reset() { x1[0] = x1[1] = y1[0] = y1[1] = 0; }
};

//==============================================================================
struct EnvCtx                               // tutto quello che serve per l'inviluppo a tempo
{
    bool    playing = false;
    int64_t label = 0;                      // campione di progetto del primo sample del blocco
    double  ppq = 0, spb = 24000;           // posizione in quarti, campioni per quarto
    double  phi = 0;                        // attacco reale della cassa rispetto alla griglia (campioni, tempo di questa corsia)
    double  kickDelay = 0;                  // ritardo applicato alla cassa (campioni)
    double  rate = 1.0;                     // quarti fra un trigger e l'altro
    const int64_t* onsets = nullptr;        // se presenti: trigger dall'audio della cassa
    int     numOnsets = 0;
    bool    bypass = false;
    bool    muted = false;
};

// Inviluppo CODA (cassa) / DUCK (basso, sub). x = campioni dal trigger, toNext = campioni al prossimo.
inline double laneEnv (int lane, double x, double toNext, double depth, double lenS, double fadeS, double sr)
{
    fadeS = std::max (1.0, std::min (fadeS, lenS * 0.95));
    const double sw = raised ((x - (lenS - fadeS)) / fadeS);          // 0 -> 1 attraverso la giunzione
    if (lane == KICK)
    {
        const double pre = 0.001 * sr;
        const double reopen = toNext < pre ? raised (1.0 - toNext / pre) : 0.0;
        return 1.0 - depth * (1.0 - std::max (1.0 - sw, reopen));
    }
    const double pre = 0.002 * sr;
    const double close = toNext < pre ? raised (toNext / pre) : 1.0;
    return 1.0 - depth * (1.0 - std::min (sw, close));
}

// Finestra che separa la zona cassa dalla zona basso quando c'e' solo il gruppo (somma sempre = 1)
inline double splitWindow (double x, double toNext, double splitS, double sr)
{
    const double xf = 0.003 * sr;
    const double close = 1.0 - raised ((x - (splitS - xf)) / xf);
    const double open = toNext < xf ? raised (1.0 - toNext / xf) : 0.0;
    return std::max (close, open);
}

//==============================================================================
class LaneDsp
{
public:
    void prepare (double sampleRate, int laneIdx)
    {
        sr = sampleRate; lane = laneIdx; L = latencyFor (sr);
        size = 1; while (size < L * 2 + 64) size <<= 1;
        for (auto& d : dl) d.assign ((size_t) size, 0.0f);
        reset();
    }
    void setLane (int l) { lane = l; }
    int latency() const  { return L; }

    void reset()
    {
        for (auto& c : ch) { for (auto& f : c.hp) f.reset(); for (auto& f : c.lp) f.reset(); c.bell.reset(); c.rot.reset(); }
        for (auto& d : dl) std::fill (d.begin(), d.end(), 0.0f);
        w = 0; snapNext = true;
    }
    void snap() { snapNext = true; }

    // io: canali in/out. pre/post: prese mono (possono essere nullptr).
    void process (float* const* io, int nch, int n, const LaneVals& p, const EnvCtx& e, float* pre, float* post)
    {
        nch = std::min (nch, 2);
        const double sm = 1.0 - std::exp (-1.0 / (0.012 * sr));
        const double smB = 1.0 - std::exp (-16.0 / (0.03 * sr));
        const bool byp = e.bypass;

        const double tGain = (e.muted ? 0.0 : 1.0) * (byp ? 1.0 : db2g (p[pGain]) * (p[pPol] > 0.5f ? -1.0 : 1.0));
        const double tDel  = byp ? (double) L : (double) L + std::round (std::clamp ((double) p[pDelay], -kRangeMs, kRangeMs) * 0.001 * sr);
        const double tPh   = byp ? 0.0 : p[pPhase];
        const double tHP   = byp ? 20.0 : p[pHP], tLP = byp ? 20000.0 : p[pLP], tLG = byp ? 0.0 : p[pLowG];
        if (snapNext)
        {
            gain = tGain; del = tDel; ph = tPh; pf = p[pPFreq]; hpf = tHP; lpf = tLP; lg = tLG; lf = p[pLowF];
            envMix = (e.playing && ! byp) ? 1.0 : 0.0; snapNext = false; coefs();
        }
        const double envT = (e.playing && ! byp) ? 1.0 : 0.0;
        const double depth = std::clamp (p[pDepth] * 0.01, 0.0, 1.0);
        const double stepS = e.spb * 0.25;
        const double lenS  = std::max (1.0, p[pLen] * 0.01 * stepS);
        const double fadeS = p[pFade] * 0.001 * sr;
        const double st[4] = { db2g (p[pSt1]), db2g (p[pSt2]), db2g (p[pSt3]), db2g (p[pSt4]) };
        const bool flatSteps = p[pSt1] == 0 && p[pSt2] == 0 && p[pSt3] == 0 && p[pSt4] == 0;
        const double stepRamp = 0.002 * sr;
        int oi = 0;

        for (int i = 0; i < n; ++i)
        {
            if ((i & 15) == 0)
            {
                ph += (tPh - ph) * smB; if (std::abs (tPh - ph) < 0.02) ph = tPh;
                pf += (p[pPFreq] - pf) * smB;
                hpf += (tHP - hpf) * smB; if (std::abs (tHP - hpf) < 0.05) hpf = tHP;
                lpf += (tLP - lpf) * smB; if (std::abs (tLP - lpf) < 1.0)  lpf = tLP;
                lg += (tLG - lg) * smB;   if (std::abs (tLG - lg) < 0.01)  lg = tLG;
                lf += (p[pLowF] - lf) * smB;
                coefs();
            }
            gain += (tGain - gain) * sm; if (std::abs (tGain - gain) < 1.0e-5) gain = tGain;
            del  += (tDel - del) * sm;   if (std::abs (tDel - del) < 0.01) del = tDel;
            envMix += (envT - envMix) * sm; if (std::abs (envT - envMix) < 1.0e-4) envMix = envT;

            // --- inviluppo e trim per passo (riferiti al contenuto in uscita: label - L)
            double g = gain;
            if (envMix > 0.0)
            {
                double eg = 1.0;
                const double beatPos = e.ppq + (i - L - e.phi - e.kickDelay) / e.spb;
                if (depth > 0.0)
                {
                    double x, toNext;
                    if (e.onsets != nullptr)
                    {
                        const double c = (double) e.label + i - L - e.kickDelay;
                        while (oi < e.numOnsets && (double) e.onsets[oi] <= c) ++oi;
                        x = oi > 0 ? c - (double) e.onsets[oi - 1] : 1.0e12;
                        toNext = oi < e.numOnsets ? (double) e.onsets[oi] - c : 1.0e12;
                    }
                    else
                    {
                        const double q = beatPos / e.rate, fr = q - std::floor (q), P = e.rate * e.spb;
                        x = fr * P; toNext = P - x;
                    }
                    eg *= laneEnv (lane, x, toNext, depth, lenS, fadeS, sr);
                }
                if (! flatSteps)
                {
                    const double q = beatPos * 4.0, fl = std::floor (q);
                    const int s = (int) (((int64_t) fl % 4 + 4) % 4);
                    const double left = (1.0 - (q - fl)) * stepS;
                    double sg = st[s];
                    if (left < stepRamp) sg += (st[(s + 1) & 3] - sg) * raised (1.0 - left / stepRamp);
                    eg *= sg;
                }
                g *= 1.0 + envMix * (eg - 1.0);
            }

            const int di = (int) del; const double fr = del - di;
            double preSum = 0, postSum = 0;
            for (int c = 0; c < nch; ++c)
            {
                auto& s = ch[(size_t) c];
                double x = io[c][i];
                if (hpOn) x = s.hp[1].high (s.hp[0].high (x));
                if (lpOn) x = s.lp[1].low (s.lp[0].low (x));
                if (lg != 0.0) x = s.bell.tick (x);
                preSum += x;
                if (s.rot.on) x = s.rot.tick (x); else s.rot.idle (x);
                auto* d = dl[(size_t) c].data();
                d[w & (size - 1)] = (float) x;
                double y = d[(w - di) & (size - 1)];
                if (fr > 1.0e-6) y += fr * (d[(w - di - 1) & (size - 1)] - y);
                y *= g;
                io[c][i] = (float) y;
                postSum += y;
            }
            ++w;
            if (pre  != nullptr) pre[i]  = (float) (preSum / nch);
            if (post != nullptr) post[i] = (float) (postSum / nch);
            envNow = envMix > 0 ? g / (std::abs (gain) > 1.0e-9 ? gain : 1.0) : 1.0;
        }
    }
    double envNow = 1.0;

private:
    void coefs()
    {
        hpOn = hpf > 20.5; lpOn = lpf < 19500.0;
        for (auto& c : ch)
        {
            if (hpOn) for (auto& f : c.hp) f.set (hpf, 0.70710678, sr);
            if (lpOn) for (auto& f : c.lp) f.set (lpf, 0.70710678, sr);
            if (lg != 0.0) c.bell.set (lf, 0.9, lg, sr);
            c.rot.set (ph, pf, sr);
        }
    }
    struct Ch { Svf hp[2], lp[2]; Bell bell; PhaseRot rot; };
    std::array<Ch, 2> ch;
    std::array<std::vector<float>, 2> dl;
    double sr = 48000; int lane = 0, L = 576, size = 2048; int w = 0;
    double gain = 1, del = 576, ph = 0, pf = 50, hpf = 20, lpf = 20000, lg = 0, lf = 55, envMix = 0;
    bool hpOn = false, lpOn = false, snapNext = true;
};

//==============================================================================
// Attacchi della cassa in tempo reale (per il trigger AUDIO)
struct OnsetDetector
{
    double sr = 48000, x1 = 0, fast = 0, slow = 0, peak = 0; int64_t last = INT64_MIN / 2;
    void prepare (double s) { sr = s; reset(); }
    void reset() { x1 = fast = slow = peak = 0; last = INT64_MIN / 2; }
    // true se a questo campione parte una cassa
    inline bool tick (double x, int64_t label)
    {
        const double d = std::abs (x - x1) * sr / 48000.0; x1 = x;    // derivata: ignora la coda grave
        fast = std::max (d, fast * (1.0 - 1.0 / (0.002 * sr)));
        const bool hit = fast > 0.18 * peak && fast > 1.0e-4 && fast > 3.0 * slow
                         && (label - last > (int64_t) (0.045 * sr) || label < last);
        slow += (fast - slow) * (1.0 / (0.012 * sr));
        peak = std::max (fast, peak * (1.0 - 1.0 / (2.5 * sr)));
        if (hit) last = label;
        return hit;
    }
};

//==============================================================================
// Sezione finale sul gruppo: contenimento dei bassi, mono sotto X Hz, clip, uscita
struct GroupVals { float clamp = 0, mono = 20, clip = 0, out = 0; };

class GroupDsp
{
public:
    void prepare (double s) { sr = s; for (auto& f : lp) f.reset(); for (auto& f : hs) f.reset(); for (auto& f : sh) { f.reset(); f.set (170.0, 0.70710678, s); } env = 0; gr = 1; cx[0] = cx[1] = 0; out = 1; ceilG = 1; }
    void process (float* const* io, int nch, int n, const GroupVals& v, bool bypass)
    {
        nch = std::min (nch, 2);
        const double sm = 1.0 - std::exp (-1.0 / (0.012 * sr));
        const bool cl = ! bypass && v.clamp < -0.05f, mo = ! bypass && v.mono > 20.5f && nch == 2, ck = ! bypass && v.clip < -0.05f;
        const double thr = db2g (v.clamp), tOut = bypass ? 1.0 : db2g (v.out), tC = db2g (std::min (0.0f, v.clip));
        const double att = 1.0 - std::exp (-1.0 / (0.0015 * sr)), rel = 1.0 - std::exp (-1.0 / (0.08 * sr));
        for (int c = 0; c < 2; ++c) lp[c].set (140.0, 0.70710678, sr);
        if (mo) for (auto& f : hs) f.set (v.mono, 0.70710678, sr);
        double minGr = 1.0;
        for (int i = 0; i < n; ++i)
        {
            double x[2] = { io[0][i], nch > 1 ? io[1][i] : io[0][i] };
            const double l0 = lp[0].low (x[0]), l1 = lp[1].low (x[1]);
            double tg = 1.0;
            if (cl)
            {
                const double a = std::max (std::abs (l0), std::abs (l1));
                env = a > env ? a : env + (a - env) * rel;
                tg = env > thr ? thr / env : 1.0;
            }
            else env = 0;
            gr += (tg - gr) * (tg < gr ? att : rel);
            if (gr > 0.9999 && tg >= 1.0) gr = 1.0;
            if (gr < 1.0)
            {
                // shelf grave dinamico: a riposo e' trasparente, quando lavora non sfasa le basse
                if ((shCount++ & 7) == 0)
                {
                    const double A = std::sqrt (gr); m1 = 1.41421356 * (A - 1.0); m2 = A * A - 1.0;
                    for (auto& f : sh) f.set (170.0 / std::sqrt (A), 0.70710678, sr);
                }
                for (int c = 0; c < nch; ++c) { double l, b; sh[c].tick (x[c], l, b); x[c] += m1 * b + m2 * l; }
            }
            else { shCount = 0; for (int c = 0; c < nch; ++c) { double l, b; sh[c].tick (x[c], l, b); } }
            minGr = std::min (minGr, gr);
            if (mo)
            {
                const double m = 0.5 * (x[0] + x[1]), s = hs[1].high (hs[0].high (0.5 * (x[0] - x[1])));
                x[0] = m + s; x[1] = m - s;
            }
            out += (tOut - out) * sm; if (std::abs (tOut - out) < 1.0e-6) out = tOut;
            ceilG += (tC - ceilG) * sm;
            for (int c = 0; c < nch; ++c)
            {
                double y = x[c];
                if (ck) y = clip (y / ceilG, cx[c]) * ceilG; else cx[c] = y / ceilG;
                io[c][i] = (float) (y * out);
            }
        }
        grDb = (float) g2db (minGr);
    }
    float grDb = 0;
private:
    static double F (double x)  // primitiva della curva morbida x - 4x^3/27 (tetto a 1)
    {
        const double a = std::abs (x);
        return a < 1.5 ? x * x * 0.5 - x * x * x * x / 27.0 : 0.9375 + (a - 1.5);
    }
    static double f (double x) { return std::abs (x) < 1.5 ? x - 4.0 * x * x * x / 27.0 : (x > 0 ? 1.0 : -1.0); }
    static double clip (double x, double& x1)       // antialiasing con primitiva (ADAA 1)
    {
        const double d = x - x1;
        const double y = std::abs (d) > 1.0e-5 ? (F (x) - F (x1)) / d : f (0.5 * (x + x1));
        x1 = x; return y;
    }
    double sr = 48000, env = 0, gr = 1, cx[2] {}, out = 1, ceilG = 1;
    Svf lp[2], hs[2], sh[2]; double m1 = 0, m2 = 0; unsigned shCount = 0;
};
} // namespace psy
