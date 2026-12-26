#include "Analysis.h"
#include <complex>
#include <numeric>

namespace psy
{
using Vec = std::vector<double>;

//============================================================================== utilita'
static void fft (std::vector<std::complex<double>>& a, bool inv)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        std::vector<std::complex<double>> tw (len / 2);
        const double ang = (inv ? 2.0 : -2.0) * kPi / (double) len;
        for (size_t k = 0; k < len / 2; ++k) tw[k] = std::polar (1.0, ang * (double) k);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * tw[k];
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
    }
    if (inv) for (auto& x : a) x /= (double) n;
}

// r[lag] = somma g[t] * x[t - lag], lag in [-maxLag, maxLag]
static Vec xcorr (const Vec& g, const Vec& x, int maxLag)
{
    size_t N = 1; while (N < g.size() + x.size()) N <<= 1;
    std::vector<std::complex<double>> A (N), B (N);
    for (size_t i = 0; i < g.size(); ++i) A[i] = g[i];
    for (size_t i = 0; i < x.size(); ++i) B[i] = x[i];
    fft (A, false); fft (B, false);
    for (size_t i = 0; i < N; ++i) A[i] *= std::conj (B[i]);
    fft (A, true);
    Vec r ((size_t) (2 * maxLag + 1));
    for (int l = -maxLag; l <= maxLag; ++l) r[(size_t) (l + maxLag)] = A[(size_t) (l < 0 ? (int) N + l : l)].real();
    return r;
}

static double median (Vec v)
{
    if (v.empty()) return 0;
    std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end());
    return v[v.size() / 2];
}
static double dB10 (double e) { return 10.0 * std::log10 (std::max (e, 1.0e-14)); }

int lowDecim (double sr) { return std::max (1, (int) std::floor (sr / 6000.0)); }

static Vec lowBandD (const Vec& x, double sr)
{
    const int D = lowDecim (sr); const double r = sr / D;
    Vec y (x);
    Svf l1, l2;
    auto lp = [&] (auto b, auto e) { l1.set (180.0, 0.5412, sr); l2.set (180.0, 1.3066, sr); l1.reset(); l2.reset(); for (auto it = b; it != e; ++it) *it = l2.low (l1.low (*it)); };
    lp (y.begin(), y.end()); lp (y.rbegin(), y.rend());
    Vec z; z.reserve (y.size() / (size_t) D + 1);
    for (size_t i = 0; i < y.size(); i += (size_t) D) z.push_back (y[i]);
    auto hp = [&] (auto b, auto e) { Svf h; h.set (20.0, 0.7071, r); for (auto it = b; it != e; ++it) *it = h.high (*it); };
    hp (z.begin(), z.end()); hp (z.rbegin(), z.rend());
    return z;
}
std::vector<double> lowBand (const std::vector<float>& x, double sr) { return lowBandD (Vec (x.begin(), x.end()), sr); }

std::string noteName (double hz)
{
    if (hz < 10) return "-";
    static const char* nm[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    const double m = 69.0 + 12.0 * std::log2 (hz / 440.0); const int k = (int) std::lround (m);
    const int c = (int) std::lround ((m - k) * 100.0);
    return std::string (nm[((k % 12) + 12) % 12]) + (c == 0 ? "" : (c > 0 ? " +" : " ") + std::to_string (c));
}

struct Energy                               // energia mobile su una finestra lunga W
{
    Vec c; int W;
    Energy (const Vec& x, int w) : c (x.size() + 1), W (std::max (2, w)) { for (size_t i = 0; i < x.size(); ++i) c[i + 1] = c[i] + x[i] * x[i]; }
    double at (double t) const
    {
        const int n = (int) c.size() - 1; int a = (int) std::lround (t) - W / 2, b = a + W;
        a = std::clamp (a, 0, n); b = std::clamp (b, 0, n);
        return b > a ? (c[(size_t) b] - c[(size_t) a]) / W : 0.0;
    }
    double maxIn (double a, double b, double step = 4.0) const { double m = 0; for (double t = a; t <= b; t += step) m = std::max (m, at (t)); return m; }
    double minIn (double a, double b, double step = 4.0) const { double m = 1e30; for (double t = a; t <= b; t += step) m = std::min (m, at (t)); return m; }
};

// ricerca della fondamentale: periodogrammi mediati nota per nota
static double fundamental (const Vec& x, double r, const std::vector<std::pair<double, double>>& segs)
{
    if (segs.empty()) return 0;
    const double f0 = 28, f1 = 150, df = 0.25; const int N = (int) ((f1 - f0) / df) + 1;
    Vec P ((size_t) N, 0.0);
    int used = 0;
    for (auto& sg : segs)
    {
        const int a = std::max (0, (int) sg.first), b = std::min ((int) x.size(), (int) sg.second);
        if (b - a < (int) (0.02 * r) || ++used > 24) continue;
        const int m = b - a;
        for (int k = 0; k < N; ++k)
        {
            const double w = 2.0 * kPi * (f0 + k * df) / r; double re = 0, im = 0, c = 1, s = 0; const double cw = std::cos (w), sw = std::sin (w);
            for (int i = 0; i < m; ++i)
            {
                const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / m), v = x[(size_t) (a + i)] * h;
                re += v * c; im += v * s; const double nc = c * cw - s * sw; s = s * cw + c * sw; c = nc;
            }
            P[(size_t) k] += (re * re + im * im);
        }
    }
    int best = 0; for (int k = 1; k < N; ++k) if (P[(size_t) k] > P[(size_t) best]) best = k;
    if (P[(size_t) best] <= 0) return 0;
    const double f = f0 + best * df, half = f * 0.5;
    if (half > f0 + 4)
    {
        const int h = (int) ((half - f0) / df);
        double m = 0; int mk = h; for (int k = std::max (1, h - 16); k <= std::min (N - 2, h + 16); ++k) if (P[(size_t) k] > m && P[(size_t) k] >= P[(size_t) k - 1] && P[(size_t) k] >= P[(size_t) k + 1]) { m = P[(size_t) k]; mk = k; }
        if (m > 0.2 * P[(size_t) best]) return f0 + mk * df;
    }
    return f;
}

//============================================================================== misura
struct LaneLevels { double kick = 0; double step[4] {}; bool active[4] {}; };

static double peakIn (const Vec& x, double a, double b)       // potenza equivalente del picco (sinusoide)
{
    double m = 0; for (int t = std::max (0, (int) a); t < std::min ((int) x.size(), (int) b); ++t) m = std::max (m, std::abs (x[(size_t) t]));
    return 0.5 * m * m;
}

static LaneLevels levels (const Vec* K, const Vec& BS, double spb, const Vec& org, double T, double J)
{
    LaneLevels out; const double st = spb * 0.25;
    if (K != nullptr)
    {
        Vec v; for (double o : org) v.push_back (peakIn (*K, o, o + std::max (J, 0.5 * st)));
        out.kick = median (v);
    }
    for (int s = 0; s < 4; ++s)
    {
        Vec v; for (double o : org) v.push_back (peakIn (BS, o + s * st + 0.35 * T, o + (s + 1) * st - 0.1 * T));
        out.step[s] = median (v);
    }
    const double mx = *std::max_element (out.step, out.step + 4);
    for (int s = 0; s < 4; ++s) out.active[s] = out.step[s] > mx * 0.03 && mx > 1e-9;
    return out;
}

static Vec fundamentalBand (Vec x, double r, double f0)       // solo la fondamentale, a fase zero
{
    auto lp = [&] (auto b, auto e) { Svf a, c; a.set (1.45 * f0, 0.5412, r); c.set (1.45 * f0, 1.3066, r); for (auto it = b; it != e; ++it) *it = c.low (a.low (*it)); };
    lp (x.begin(), x.end()); lp (x.rbegin(), x.rend());
    return x;
}

// Segnale analitico: ampiezza e fase istantanee della fondamentale
static std::vector<std::complex<double>> analytic (const Vec& x)
{
    size_t N = 1; while (N < x.size()) N <<= 1;
    std::vector<std::complex<double>> z (N); for (size_t i = 0; i < x.size(); ++i) z[i] = x[i];
    fft (z, false); for (size_t i = 1; i < N / 2; ++i) z[i] *= 2.0; for (size_t i = N / 2 + 1; i < N; ++i) z[i] = 0;
    fft (z, true); z.resize (x.size()); return z;
}

static Metrics measureLF (const std::array<const Vec*, NLANES>& q, double r, double spb, const Vec& org, double targetDb, double f0)
{
    Metrics m; const double T = r / f0; size_t n = 0;
    for (auto* v : q) if (v != nullptr && ! v->empty()) n = n == 0 ? v->size() : std::min (n, v->size());
    if (n < 200 || org.empty()) return m;
    Vec bs (n, 0.0); std::vector<std::vector<std::complex<double>>> z;
    for (int i = 0; i < NLANES; ++i)
        if (q[(size_t) i] != nullptr && ! q[(size_t) i]->empty())
        {
            if (i != KICK) for (size_t t = 0; t < n; ++t) bs[t] += (*q[(size_t) i])[t];
            z.push_back (analytic (fundamentalBand (*q[(size_t) i], r, f0)));
        }
    const int a = (int) org.front(), b = (int) std::min ((double) n, org.back() + spb); double mx = 0;
    for (int t = a; t < b; t += 2) { double e = 0; for (auto& v : z) e += std::norm (v[(size_t) t]); mx = std::max (mx, e); }
    if (mx < 1.0e-9) return m;
    double num = 0, den = 0; Vec loss; int tot = 0;
    for (int t = a; t < b; t += 2)
    {
        ++tot; double ind = 0, m1 = 0, m2 = 0; std::complex<double> sum = 0;
        for (auto& v : z) { const double e = std::norm (v[(size_t) t]); ind += e; sum += v[(size_t) t]; if (e > m1) { m2 = m1; m1 = e; } else m2 = std::max (m2, e); }
        if (ind < 0.02 * mx) continue;
        for (size_t i = 0; i < z.size(); ++i) for (size_t j = i + 1; j < z.size(); ++j) { num += (z[i][(size_t) t] * std::conj (z[j][(size_t) t])).real(); den += std::abs (z[i][(size_t) t]) * std::abs (z[j][(size_t) t]); }
        if (m2 > 0.03 * m1) loss.push_back (dB10 (std::norm (sum) / ind));
    }
    m.valid = true;
    m.overlap = tot > 0 ? (double) loss.size() / tot : 0;
    if (m.overlap > 0.01 && den > 1e-12)
    {
        m.corr = std::clamp (num / den, -1.0, 1.0);
        std::sort (loss.begin(), loss.end()); m.cancelDb = std::min (0.0, loss[loss.size() / 50]);
    }
    const Vec* K = q[KICK]; const bool hasK = K != nullptr && ! K->empty();
    const auto lv = levels (hasK ? K : nullptr, bs, spb, org, T, spb * 0.25);
    double lo = 1e9, hi = -1e9, err = 0;
    for (int s = 0; s < 4; ++s) if (lv.active[s] && ! (hasK && s == 0))
    {
        const double d = dB10 (lv.step[s]); lo = std::min (lo, d); hi = std::max (hi, d);
        if (hasK && lv.kick > 1e-9) err = std::max (err, std::abs (d - (dB10 (lv.kick) + targetDb)));
    }
    if (hi > lo) err = std::max (err, hi - lo);
    m.volErrDb = err;
    return m;
}

Metrics measureLow (const std::array<const std::vector<double>*, NLANES>& low, double rate, double spbLow, const std::vector<double>& originsLow, double targetDb, double f0)
{
    return measureLF (low, rate, spbLow, originsLow, targetDb, f0);
}

//============================================================================== simulazione con lo stesso motore audio
struct Sim { std::array<Vec, NLANES> lane; };

static Sim simulate (const AnaInput& in, const std::array<std::vector<float>, NLANES>& pre, const std::array<LaneVals, NLANES>& vals,
                     double phi, const std::array<double, NLANES>& pdc, const std::array<double, NLANES>& fader)
{
    Sim out; const int L = latencyFor (in.sr);
    for (int i = 0; i < NLANES; ++i)
    {
        if (! in.has[(size_t) i]) continue;
        LaneVals v = vals[(size_t) i]; v[pHP] = 20; v[pLP] = 20000; v[pLowG] = 0;     // la presa "pre" e' gia' dopo i filtri
        LaneDsp d; d.prepare (in.sr, i);
        std::vector<float> x (pre[(size_t) i]); x.resize ((size_t) (in.n + L), 0.0f);
        EnvCtx e; e.playing = true; e.label = 0; e.ppq = in.ppq0; e.spb = in.sr * 60.0 / in.bpm;
        e.phi = phi + pdc[KICK] - pdc[(size_t) i];
        e.kickDelay = in.has[KICK] ? std::round (vals[KICK][pDelay] * 0.001 * in.sr) : 0.0;
        float* io[1] = { x.data() };
        d.process (io, 1, (int) x.size(), v, e, nullptr, nullptr);
        const int sh = L + (int) std::lround (pdc[KICK] - pdc[(size_t) i]);
        Vec y ((size_t) in.n, 0.0);
        for (int t = 0; t < in.n; ++t) { const int s = t + sh; if (s >= 0 && s < (int) x.size()) y[(size_t) t] = fader[(size_t) i] * x[(size_t) s]; }
        out.lane[(size_t) i] = std::move (y);
    }
    return out;
}

static Vec rotLF (const Vec& x, double theta, double f, double r, bool neg)
{
    PhaseRot p; p.set (std::fmod (theta + 720.0, 360.0), f, r); Vec y (x.size());
    for (size_t i = 0; i < x.size(); ++i) { const double v = p.on ? p.tick (x[i]) : x[i]; y[i] = neg ? -v : v; }
    return y;
}
static double circ (double th) { th = std::fmod (th + 720.0, 360.0); return std::min (th, 360.0 - th) / 180.0; }

//============================================================================== catena reale: ritardi e fader
// Minimi quadrati congiunti: gruppo = somma g[i] * slave[i](t - lag[i]). Serve perche' non diamo per scontato
// che l'host compensi le posizioni di progetto, e per leggere i fader delle tracce.
static double solveGains (const double A[3][3], const double* c, const int* idx, int m, double* g)
{
    double M[3][4] {};
    for (int i = 0; i < m; ++i) { for (int j = 0; j < m; ++j) M[i][j] = A[idx[i]][idx[j]]; M[i][i] *= 1.0 + 1e-6; M[i][3] = c[idx[i]]; }
    for (int i = 0; i < m; ++i)
    {
        int pv = i; for (int k = i + 1; k < m; ++k) if (std::abs (M[k][i]) > std::abs (M[pv][i])) pv = k;
        if (std::abs (M[pv][i]) < 1e-18) return -1;
        if (pv != i) for (int j = 0; j < 4; ++j) std::swap (M[i][j], M[pv][j]);
        for (int k = 0; k < m; ++k) if (k != i) { const double f = M[k][i] / M[i][i]; for (int j = i; j < 4; ++j) M[k][j] -= f * M[i][j]; }
    }
    double e = 0; for (int i = 0; i < m; ++i) { g[idx[i]] = M[i][3] / M[i][i]; e += g[idx[i]] * c[idx[i]]; }
    return e;                                                  // energia spiegata
}

static void locate (const AnaInput& in, AnaResult& R)
{
    const double sr = in.sr; const int D = std::max (1, (int) (sr / 11000.0)); const double r = sr / D;
    auto dec = [&] (const std::vector<float>& x) { Svf a, b; a.set (0.4 * r, 0.5412, sr); b.set (0.4 * r, 1.3066, sr); Vec y; for (int i = 0; i < in.n; ++i) { const double v = b.low (a.low (x[(size_t) i])); if (i % D == 0) y.push_back (v); } return y; };
    auto hf = [&] (const Vec& x) { Svf a, b; a.set (300.0, 0.7071, r); b.set (300.0, 0.7071, r); Vec y (x); for (auto& v : y) v = b.high (a.high (v)); return y; };
    auto en = [] (const Vec& x) { double e = 0; for (double v : x) e += v * v; return e; };

    const Vec G = dec (in.group), Gh = hf (G); std::array<Vec, NLANES> O, Oh; std::array<bool, NLANES> use {}, rich {};
    std::array<int, NLANES> lag {}; std::array<double, NLANES> g { 1, 1, 1 };
    const int ML = (int) (0.15 * r), base = (int) std::lround (latencyFor (sr) / (double) D);
    for (int i = 0; i < NLANES; ++i)
        if (in.has[(size_t) i])
        {
            O[(size_t) i] = dec (in.post[(size_t) i]); Oh[(size_t) i] = hf (O[(size_t) i]); const double e = en (O[(size_t) i]);
            use[(size_t) i] = e > 1e-6; rich[(size_t) i] = en (Oh[(size_t) i]) > 0.004 * e; lag[(size_t) i] = base;
        }
    if (en (G) < 1e-6 || ! (use[0] || use[1] || use[2])) return;
    auto shifted = [&] (const Vec& x, int l) { Vec y (x.size(), 0.0); for (int t = std::max (0, l); t < (int) x.size() + std::min (0, l); ++t) y[(size_t) t] = x[(size_t) (t - l)]; return y; };

    // cerca il ritardo migliore della corsia i tenendo ferme le altre
    auto search = [&] (int i, const Vec& T, const std::array<Vec, NLANES>& X, const std::array<bool, NLANES>& on, double hint, int from, int to)
    {
        double A[3][3] {}, c[3] {}; int idx[3], m = 0; std::array<Vec, NLANES> S, cx;
        for (int j = 0; j < NLANES; ++j) if (on[(size_t) j] || j == i) idx[m++] = j;
        for (int a = 0; a < m; ++a) { const int j = idx[a]; if (j == i) continue; S[(size_t) j] = shifted (X[(size_t) j], lag[(size_t) j]); }
        for (int a = 0; a < m; ++a) for (int b = 0; b < m; ++b) { const int j = idx[a], k = idx[b]; if (j == i || k == i) continue; double v = 0; for (size_t t = 0; t < T.size(); ++t) v += S[(size_t) j][t] * S[(size_t) k][t]; A[j][k] = v; }
        for (int a = 0; a < m; ++a) { const int j = idx[a]; if (j == i) continue; double v = 0; for (size_t t = 0; t < T.size(); ++t) v += S[(size_t) j][t] * T[t]; c[j] = v; cx[(size_t) j] = xcorr (S[(size_t) j], X[(size_t) i], ML); }
        const Vec cg = xcorr (T, X[(size_t) i], ML); A[i][i] = en (X[(size_t) i]); const double tot = en (T);
        double best = -1e30; int bl = lag[(size_t) i];
        for (int l = std::max (-ML, from); l <= std::min (ML, to); ++l)
        {
            c[i] = cg[(size_t) (l + ML)];
            for (int a = 0; a < m; ++a) { const int j = idx[a]; if (j != i) A[i][j] = A[j][i] = cx[(size_t) j][(size_t) (l + ML)]; }
            double gg[3] {}; const double e = solveGains (A, c, idx, m, gg); if (gg[i] <= 0.0) continue;
            const double s = e / tot - 0.002 * std::min (4.0, std::abs (l - hint) / (0.01 * r));
            if (s > best) { best = s; bl = l; }
        }
        lag[(size_t) i] = bl;
    };
    std::array<bool, NLANES> on {};
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < NLANES; ++i) if (use[(size_t) i] && rich[(size_t) i]) { search (i, Gh, Oh, on, i == KICK || ! on[KICK] ? base : lag[KICK], -ML, ML); on[(size_t) i] = true; }
    const int ref = on[KICK] ? KICK : (on[BASS] ? BASS : SUB);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < NLANES; ++i) if (use[(size_t) i] && ! rich[(size_t) i]) { search (i, G, O, on, on[(size_t) ref] ? lag[(size_t) ref] : base, -ML, ML); on[(size_t) i] = true; }

    // rifinitura al campione + ipotesi "tutto gia' compensato dall'host"
    std::array<int, NLANES> fl {}; for (int i = 0; i < NLANES; ++i) fl[(size_t) i] = lag[(size_t) i] * D;
    auto fit = [&] (const std::array<int, NLANES>& L, std::array<double, NLANES>& gOut)
    {
        double A[3][3] {}, c[3] {}, eT = 1e-20; int idx[3], m = 0; for (int i = 0; i < NLANES; ++i) if (on[(size_t) i]) idx[m++] = i;
        const int q = 1; for (int t = 0; t < in.n; t += q)
        {
            double x[3] {}; for (int a = 0; a < m; ++a) { const int u = t - L[(size_t) idx[a]]; x[idx[a]] = u >= 0 && u < in.n ? in.post[(size_t) idx[a]][(size_t) u] : 0.0; }
            const double y = in.group[(size_t) t]; eT += y * y;
            for (int a = 0; a < m; ++a) { c[idx[a]] += y * x[idx[a]]; for (int b = 0; b < m; ++b) A[idx[a]][idx[b]] += x[idx[a]] * x[idx[b]]; }
        }
        double gg[3] { 1, 1, 1 }; const double e = solveGains (A, c, idx, m, gg); for (int i = 0; i < NLANES; ++i) gOut[(size_t) i] = gg[i];
        for (int a = 0; a < m; ++a) if (gg[idx[a]] <= 0) return -1.0;
        return e / eT;
    };
    double bestFit = fit (fl, g);
    for (int step = D; step >= 1; step = step > 1 ? step / 2 : 0)
        for (int it = 0; it < 3; ++it)
        {
            bool moved = false;
            for (int i = 0; i < NLANES; ++i) if (on[(size_t) i]) for (int d : { -step, step })
            {
                auto L2 = fl; L2[(size_t) i] += d; std::array<double, NLANES> g2; const double f = fit (L2, g2);
                if (f > bestFit + 1e-7) { bestFit = f; fl = L2; g = g2; moved = true; }
            }
            if (! moved) break;
        }
    std::array<int, NLANES> eq; eq.fill (fl[(size_t) ref]); std::array<double, NLANES> gq; const double fq = fit (eq, gq);
    if (fq > bestFit - 0.0015) { bestFit = std::max (bestFit, fq); fl = eq; g = gq; }

    R.match = std::clamp (bestFit, 0.0, 1.0);
    if (R.match > 0.8)
        for (int i = 0; i < NLANES; ++i) { R.pdc[(size_t) i] = on[(size_t) i] ? fl[(size_t) i] : fl[(size_t) ref]; if (on[(size_t) i]) R.fader[(size_t) i] = std::clamp (g[(size_t) i], 0.01, 8.0); }
    else
    {
        R.pdc = {};
        R.notes.push_back ("Il gruppo non corrisponde alla somma degli slave (" + std::to_string ((int) (R.match * 100)) + "%): metti PsyPhase come ultimo insert sulle tracce e come primo sul gruppo.");
    }
}

//============================================================================== analisi
AnaResult analyse (const AnaInput& in)
{
    AnaResult R; for (int i = 0; i < NLANES; ++i) R.val[(size_t) i] = in.cur[(size_t) i];
    R.phi = in.phi; R.pdc = in.pdc;
    const double sr = in.sr, spb = sr * 60.0 / in.bpm; const int D = lowDecim (sr); const double r = sr / D;
    AnaInput w (in);
    if (in.n < (int) (spb * 2)) { R.notes.push_back ("Audio insufficiente: fai suonare almeno mezza battuta."); return R; }

    // ---- 1. solo gruppo: attacco cassa sulla somma, poi divisione in zone
    auto findOnsets = [&] (const std::vector<float>& x, double phi0, double winS, Vec& off, Vec& org)
    {
        off.clear(); org.clear();
        std::vector<float> d ((size_t) in.n); for (int i = 1; i < in.n; ++i) d[(size_t) i] = std::abs (x[(size_t) i] - x[(size_t) i - 1]);
        const float pk = *std::max_element (d.begin(), d.end()); if (pk < 1.0e-5f) return;
        const double b0 = std::ceil (in.ppq0);
        Vec pks; std::vector<std::pair<double, double>> cand;
        for (double b = b0; ; b += 1.0)
        {
            const double nom = (b - in.ppq0) * spb + phi0; if (nom + winS >= in.n) break;
            const int a = (int) (nom - winS), z = (int) (nom + winS); if (a < 2) continue;
            // salto di energia: 2 ms dopo contro 4 ms prima, sulla derivata
            const int A = std::max (2, (int) (0.002 * sr)), B = 2 * A; double best = 0; int bt = -1;
            double ea = 0, eb = 1e-12; for (int i = 0; i < A; ++i) ea += d[(size_t) std::min (in.n - 1, a + i)]; for (int i = 1; i <= B; ++i) eb += d[(size_t) std::max (0, a - i)];
            for (int t = a; t < z && t + A < in.n; ++t)
            {
                const double sc = ea / A - 1.5 * eb / B; if (sc > best) { best = sc; bt = t; }
                ea += d[(size_t) (t + A)] - d[(size_t) t]; eb += d[(size_t) t] - (t - B >= 0 ? d[(size_t) (t - B)] : 0.0f);
            }
            if (bt < 0) continue;
            float lm = 0; for (int t = bt; t < std::min (in.n, bt + 2 * A); ++t) lm = std::max (lm, d[(size_t) t]);
            int on = bt; for (int t = std::max (1, bt - A); t < std::min (in.n, bt + 2 * A); ++t) if (d[(size_t) t] > 0.15f * lm) { on = t; break; }
            cand.push_back ({ on - (nom - phi0), (double) on }); pks.push_back (lm);
        }
        const double ref = median (pks);
        for (size_t i = 0; i < cand.size(); ++i) if (pks[i] > 0.3 * ref) { off.push_back (cand[i].first); org.push_back (cand[i].second); }
    };

    Vec off, org; double phi = in.phi; bool gridOk = true;
    std::array<std::vector<float>, NLANES> pre = in.pre;

    if (! in.linked)
    {
        w.has = { true, true, false }; R.pdc = {}; w.pdc = {};
        findOnsets (in.group, 0.0, 0.020 * sr, off, org);
        if (! off.empty()) phi = median (off);
        pre[KICK].assign ((size_t) in.n, 0); pre[BASS].assign ((size_t) in.n, 0);
        for (int i = 0; i < in.n; ++i)
        {
            const double q = in.ppq0 + (i - phi) / spb, x = (q - std::floor (q)) * spb;
            const double wk = splitWindow (x, spb - x, in.splitPct * 0.01 * spb * 0.25, sr);
            pre[KICK][(size_t) i] = (float) (in.group[(size_t) i] * wk); pre[BASS][(size_t) i] = (float) (in.group[(size_t) i] * (1.0 - wk));
        }
        for (int l = 0; l < 2; ++l)
        {
            LaneVals f; f[pHP] = in.cur[(size_t) l][pHP]; f[pLP] = in.cur[(size_t) l][pLP]; f[pLowG] = in.cur[(size_t) l][pLowG]; f[pLowF] = in.cur[(size_t) l][pLowF];
            LaneDsp dsp; dsp.prepare (sr, l); EnvCtx e; e.spb = spb; std::vector<float> tmp (pre[(size_t) l]); float* io[1] = { tmp.data() };
            dsp.process (io, 1, in.n, f, e, pre[(size_t) l].data(), nullptr);
        }
    }
    else
    {
        // ---- 2. allineamento reale sul gruppo: dove arriva ogni slave e con che volume
        if ((int) in.group.size() == in.n) locate (in, R);
        if (in.has[KICK])
        {
            findOnsets (in.pre[KICK], 0.0, std::min (0.045 * sr, 0.22 * spb), off, org);
            if (! off.empty()) phi = median (off);
        }
    }
    if (! off.empty()) { Vec dv; for (double o : off) dv.push_back (std::abs (o - phi)); if (median (dv) > 0.0015 * sr) gridOk = false; }
    const bool hasK = w.has[KICK] && ! org.empty(), hasB = w.has[BASS], hasS = w.has[SUB];
    if (! gridOk) R.notes.push_back ("La cassa non cade sempre sul quarto: usa TRIGGER = CASSA.");
    if (org.empty()) for (double b = std::ceil (in.ppq0); (b - in.ppq0) * spb < in.n; b += 1.0) org.push_back ((b - in.ppq0) * spb + phi);
    while (! org.empty() && org.front() < 0.02 * sr) org.erase (org.begin());
    while (! org.empty() && org.back() + spb * 1.02 > in.n) org.pop_back();
    if (org.size() < 1 || (! hasB && ! hasS)) { R.notes.push_back (hasK ? "Non sento basso o sub." : "Non sento la cassa."); return R; }
    R.phi = phi;

    // ---- 3. tutto nel tempo della cassa, volume dei fader compreso, banda grave
    std::array<Vec, NLANES> P, q;
    for (int i = 0; i < NLANES; ++i)
    {
        if (! w.has[(size_t) i]) continue;
        const int sh = (int) std::lround (R.pdc[KICK] - R.pdc[(size_t) i]); Vec y ((size_t) in.n, 0.0);
        for (int t = 0; t < in.n; ++t) { const int s = t + sh; if (s >= 0 && s < in.n) y[(size_t) t] = R.fader[(size_t) i] * pre[(size_t) i][(size_t) s]; }
        q[(size_t) i] = lowBandD (y, sr); P[(size_t) i] = std::move (y);
    }
    const size_t nq = q[hasB ? BASS : SUB].size(); const double sq = spb / D, stq = sq * 0.25;
    Vec o; for (double x : org) o.push_back (x / D);
    if (! hasB) q[BASS].assign (nq, 0.0);
    if (! hasS) q[SUB].assign (nq, 0.0);
    if (! w.has[KICK]) q[KICK].assign (nq, 0.0);

    std::vector<std::pair<double, double>> segB, segK;
    for (double x : o) for (int s = 1; s < 4; ++s) segB.push_back ({ x + s * stq, x + (s + 1) * stq });
    if (hasB) R.freq[BASS] = fundamental (q[BASS], r, segB);
    if (hasS) R.freq[SUB]  = fundamental (q[SUB], r, segB);
    double eB = 0, eS = 0; for (double v : q[BASS]) eB += v * v; for (double v : q[SUB]) eS += v * v;
    const double fB = std::clamp (eS > eB ? R.freq[SUB] : R.freq[BASS], 30.0, 120.0), T = r / fB;

    auto coherence = [&] (const Vec& x)
    {
        const int m = (int) sq; Vec av ((size_t) m, 0.0); double tot = 0; const double M = (double) o.size(); if (M < 3) return 1.0;
        for (double x0 : o) for (int t = 0; t < m; ++t) { const size_t k = (size_t) (x0 + t); if (k < x.size()) { av[(size_t) t] += x[k] / M; tot += x[k] * x[k] / M; } }
        double e = 0; for (double v : av) e += v * v;
        return tot > 1e-12 ? std::clamp ((e / tot - 1.0 / M) / (1.0 - 1.0 / M), 0.0, 1.0) : 1.0;
    };
    if (hasB && eB > 0.003 * (eB + eS)) R.coher[BASS] = coherence (q[BASS]);
    if (hasS) R.coher[SUB] = coherence (q[SUB]);

    // ---- 4. giunzione: quando entra davvero il primo basso dopo la cassa
    double bsOff = phi / D;                 // attacco basso rispetto al passo, stessa origine della griglia
    {
        Vec bs ((size_t) in.n, 0.0); if (hasB) for (int t = 0; t < in.n; ++t) bs[(size_t) t] += P[BASS][(size_t) t]; if (hasS) for (int t = 0; t < in.n; ++t) bs[(size_t) t] += P[SUB][(size_t) t];
        const int W1 = std::max (4, (int) (0.0015 * sr)); Vec e ((size_t) in.n, 0.0); double acc = 0;
        for (int t = 1; t < in.n; ++t) { const double d = std::abs (bs[(size_t) t] - bs[(size_t) t - 1]); acc += (d - acc) / W1; e[(size_t) t] = acc; }
        // Il basso parte sulla griglia oppure spostato quanto la cassa (host che non compensa): decide il contrasto.
        auto contrast = [&] (double shift)
        {
            double pre_ = 1e-12, post_ = 0; const int w3 = (int) (0.003 * sr);
            for (double x0 : org) for (int s = 1; s < 4; ++s)
            {
                const int t = (int) (x0 - phi + s * spb * 0.25 + shift); if (t - w3 < 0 || t + w3 + W1 >= in.n) continue;
                for (int k = 0; k < w3; ++k) { post_ += e[(size_t) (t + W1 / 2 + k)]; pre_ += e[(size_t) (t - w3 + k)]; }
            }
            return post_ / pre_;
        };
        bsOff = std::abs (phi) < 0.002 * sr || contrast (0.0) >= contrast (phi) ? 0.0 : phi / D;
    }
    auto sumBS = [&] (const Vec& b, const Vec& s) { Vec y (nq); for (size_t t = 0; t < nq; ++t) y[t] = b[t] + s[t]; return y; };
    int firstStep = 1;
    {
        const auto lv = levels (nullptr, sumBS (q[BASS], q[SUB]), sq, o, T, stq);
        for (int s = 1; s < 4; ++s) if (lv.active[s]) { firstStep = s; break; }
    }
    double J = firstStep * stq + bsOff - phi / D; J = std::clamp (J, 0.5 * stq, 3.2 * stq);   // campioni LF dall'attacco della cassa

    LaneVals &vK = R.val[KICK], &vB = R.val[BASS], &vS = R.val[SUB];
    const double msq = r * 0.001;
    const double curKd = std::round (vK[pDelay] * msq);

    // ---- 5. sub contro basso
    double thS = vS[pPhase], dS = vS[pDelay]; bool polS = vS[pPol] > 0.5f;
    double thB = vB[pPhase], dB = vB[pDelay]; bool polB = vB[pPol] > 0.5f;
    if (in.doPhase) { thS = dS = thB = dB = 0; polS = polB = false; vK[pPhase] = 0; vK[pPol] = 0; vK[pDelay] = 0; }
    const double kd = in.doPhase ? 0.0 : curKd;
    const bool pairSB = hasB && hasS && eB > 0.004 * eS && eS > 0.004 * eB;
    if (in.doPhase && pairSB)
    {
        const Vec& b = q[BASS]; double nb = 0; for (double v : b) nb += v * v;
        const int dm = (int) (4.0 * msq); double best = -1e30;
        auto tryTh = [&] (double th, int d0, int d1, int dstep)
        {
            const Vec s = rotLF (q[SUB], th, fB, r, false); double ns = 0; for (double v : s) ns += v * v;
            for (int d = d0; d <= d1; d += dstep)
            {
                double c = 0; for (int t = std::max (0, d); t < (int) nq + std::min (0, d); ++t) c += b[(size_t) t] * s[(size_t) (t - d)];
                const double rho = c / std::sqrt (nb * ns + 1e-20);
                for (int pl = 0; pl < 2; ++pl)
                {
                    const double sc = (pl ? -rho : rho) - 0.004 * std::abs (d) / msq - 0.03 * circ (th) - 0.004 * pl;
                    if (sc > best) { best = sc; thS = th; dS = d / msq; polS = pl != 0; }
                }
            }
        };
        for (int k = 0; k < 24; ++k) tryTh (k * 15.0, -dm, dm, 1);
        const double c = thS; const int dc = (int) std::lround (dS * msq);
        for (double a = -12.5; a <= 12.5; a += 2.5) tryTh (std::fmod (c + a + 360.0, 360.0), dc - 1, dc + 1, 1);
    }

    // ---- 6. serve chiudere la coda? serve togliere il basso sotto la cassa?
    Vec bsRaw = sumBS (rotLF (q[BASS], thB, fB, r, polB), rotLF (q[SUB], thS, fB, r, polS));
    double lenB = J, fadeB = 5.0 * msq, lenK = J, fadeK = std::clamp (0.5 * T, 6.0 * msq, 12.0 * msq);
    bool needTail = false; bool needDuck[NLANES] {};
    double Kpk = 0, Bl = 0;
    {
        Energy eK (q[KICK], (int) T), eBS (bsRaw, (int) T); Vec a, b, c;
        for (double x : o) { a.push_back (eK.maxIn (x + 0.1 * stq, x + J)); b.push_back (eK.maxIn (x + J + 0.25 * T, x + J + 1.2 * T)); c.push_back (eBS.maxIn (x + J + 0.5 * T, x + J + stq - 0.25 * T)); }
        Kpk = median (a); Bl = median (c);
        needTail = hasK && median (b) > Kpk * 1.0e-3;                        // coda sopra -30 dB
        for (int l : { (int) BASS, (int) SUB })
        {
            if (! w.has[(size_t) l]) continue;
            Energy e (q[(size_t) l], (int) T); Vec u, v;
            for (double x : o) { u.push_back (e.maxIn (x + 0.2 * T, x + J - 0.6 * T)); v.push_back (e.maxIn (x + J + 0.5 * T, x + J + stq - 0.25 * T)); }
            needDuck[l] = hasK && median (v) > 1e-10 && median (u) > median (v) * 0.004;   // basso sotto la cassa sopra -24 dB
        }
    }
    const double pctPerLF = 100.0 / stq;
    auto envLF = [&] (const Vec& x, int lane, double depth, double len, double fade)
    {
        Vec y (x); if (depth <= 0) return y;
        for (size_t m = 0; m < o.size(); ++m)
        {
            const double a = o[m] + kd, z = m + 1 < o.size() ? o[m + 1] + kd : a + sq;
            for (int t = std::max (0, (int) std::ceil (a)); t < std::min ((int) nq, (int) std::ceil (z)); ++t) y[(size_t) t] *= laneEnv (lane, t - a, z - t, depth, len, fade, r);
        }
        return y;
    };
    if (in.doTail)
    {
        if (needTail)       { vK[pDepth] = 100; vK[pLen] = (float) (lenK * pctPerLF); vK[pFade] = (float) (fadeK / msq); }
        if (needDuck[BASS]) { vB[pDepth] = 100; vB[pLen] = (float) (lenB * pctPerLF); vB[pFade] = 5; }
        if (needDuck[SUB])  { vS[pDepth] = 100; vS[pLen] = (float) (lenB * pctPerLF); vS[pFade] = 5; }
    }

    // ---- 7. cassa contro basso+sub, sulla giunzione
    auto junctionCost = [&] (const Vec& k, const Vec& bs, double refPre, double lvB, double& dip, double& bump)
    {
        Vec s (nq); for (size_t t = 0; t < nq; ++t) s[t] = k[t] + bs[t];
        Energy e (s, (int) T); Vec dv, bv; const double top = std::max (Kpk, lvB), low = std::min (refPre, lvB);
        for (double x : o) { dv.push_back (dB10 (e.minIn (x + J - T, x + J + 0.75 * T, 3) / low)); bv.push_back (dB10 (e.maxIn (x + J - 0.75 * T, x + J + T, 3) / top)); }
        dip = std::min (0.0, median (dv)); bump = std::max (0.0, median (bv));
        return -dip + 0.5 * bump;
    };
    auto preLevel = [&] (const Vec& k) { Energy e (k, (int) T); Vec v; for (double x : o) v.push_back (e.at (x + J - 0.5 * T - 0.6 * T)); return std::max (median (v), 1e-12); };

    double commonTh = 0, commonD = 0; bool commonPol = false;
    if (in.doPhase && hasK && Kpk > 1e-9 && Bl > 1e-9)
    {
        const Vec& kr = q[KICK]; const Vec kE = envLF (kr, KICK, vK[pDepth] * 0.01, vK[pLen] / pctPerLF, vK[pFade] * msq);
        const double refPre = preLevel (kr);
        Energy eKr (kr, (int) T); Vec ov; for (double x : o) ov.push_back (eKr.at (x + J + 0.5 * T)); const bool overlaps = median (ov) > Kpk * 2.5e-4;
        double best = -1e30, dip, bump;
        const size_t S6 = (size_t) std::max (1, (int) (r / 800.0));           // la fondamentale basta a ~800 Hz
        auto slow = [&] (const Vec& x) { const Vec f = fundamentalBand (x, r, fB); Vec y; for (size_t i = 0; i < f.size(); i += S6) y.push_back (f[i]); return analytic (y); };
        const auto zk = slow (kE);
        auto eval = [&] (double th, int d, int polMask)
        {
            const Vec b0 = rotLF (q[BASS], thB + th, fB, r, polB), s0 = rotLF (q[SUB], thS + th, fB, r, polS);
            Vec y (nq, 0.0); const int db = d + (int) std::lround (dB * msq), ds = d + (int) std::lround (dS * msq);
            for (int t = 0; t < (int) nq; ++t) { const int a = t - db, c = t - ds; if (a >= 0 && a < (int) nq) y[(size_t) t] += b0[(size_t) a]; if (c >= 0 && c < (int) nq) y[(size_t) t] += s0[(size_t) c]; }
            double rho = 0;
            if (overlaps)
            {
                double c = 0, a2 = 1e-20, b2 = 1e-20;
                for (double x : o) for (int t = std::max (0, (int) (x + J - 0.75 * T)); t < std::min ((int) nq, (int) (x + J + 1.25 * T)); ++t) { c += kr[(size_t) t] * y[(size_t) t]; a2 += kr[(size_t) t] * kr[(size_t) t]; b2 += y[(size_t) t] * y[(size_t) t]; }
                rho = c / std::sqrt (a2 * b2);
            }
            for (int pl = 0; pl < 2; ++pl)
            {
                if (! (polMask & (1 << pl))) continue;
                Vec z (y); if (pl) for (auto& v : z) v = -v;
                const Vec zE = needDuck[BASS] || needDuck[SUB] ? envLF (z, BASS, 1.0, lenB, fadeB) : z;
                const double jc = junctionCost (kE, zE, refPre, Bl, dip, bump);
                double al = 0;
                if (overlaps)
                {
                    const auto zb = slow (zE); double nu = 0, de = 1e-20;
                    for (size_t t = (size_t) o.front() / S6; t < std::min (zb.size(), (size_t) (o.back() + sq) / S6); ++t) { nu += (zk[t] * std::conj (zb[t])).real(); de += std::abs (zk[t]) * std::abs (zb[t]); }
                    al = 0.75 * nu / de + 0.25 * (pl ? -rho : rho);
                }
                const double sc = al - 0.06 * std::min (jc, 20.0) - 0.02 * std::abs (d) / msq - 0.04 * circ (th) - 0.01 * pl;
                if (sc > best) { best = sc; commonTh = th; commonD = d / msq; commonPol = pl != 0; }
            }
        };
        const int one = std::max (1, (int) std::lround (msq));
        eval (0.0, 0, 1); const double neutral = best;
        for (int k = 0; k < 24; ++k) for (int d = -3; d <= 3; ++d) eval (k * 15.0, d * one, 3);
        const double c = commonTh; const int dc = (int) std::lround (commonD * msq), pm = commonPol ? 2 : 1;
        for (double a = -10; a <= 10; a += 2.5) for (int d = -one / 2; d <= one / 2; d += std::max (1, one / 3)) eval (std::fmod (c + a + 360.0, 360.0), dc + d, pm);
        if (! in.linked && best - neutral < 0.08) { commonTh = commonD = 0; commonPol = false; }     // sulla somma si tocca la fase solo se serve davvero
        if (! overlaps && in.linked) R.notes.push_back ("La cassa finisce prima che entri il basso: tra i due non c'e' fase da correggere.");
    }
    if (in.doPhase)
    {
        vB[pPhase] = (float) std::fmod (thB + commonTh + 360.0, 360.0); vS[pPhase] = (float) std::fmod (thS + commonTh + 360.0, 360.0);
        vB[pDelay] = (float) (dB + commonD); vS[pDelay] = (float) (dS + commonD);
        vB[pPol] = (polB != commonPol) ? 1.0f : 0.0f; vS[pPol] = (polS != commonPol) ? 1.0f : 0.0f;
        for (auto* v : { &vB, &vS }) (*v)[pPFreq] = (float) std::clamp (fB, 30.0, 200.0);
        if (! hasB) { vB[pPhase] = vB[pDelay] = vB[pPol] = 0; }
        if (! hasS) { vS = in.cur[SUB]; }
    }

    // ---- 8. volumi: livello della cassa, dei quattro passi e bilanciamento
    auto shaped = [&] (int l, bool withGain)
    {
        const LaneVals& v = R.val[(size_t) l]; Vec y = rotLF (q[(size_t) l], v[pPhase], v[pPFreq], r, v[pPol] > 0.5f); const int d = (int) std::lround (v[pDelay] * msq);
        Vec z (nq, 0.0); for (int t = 0; t < (int) nq; ++t) { const int a = t - d; if (a >= 0 && a < (int) nq) z[(size_t) t] = y[(size_t) a] * (withGain ? db2g (v[pGain]) : 1.0); }
        return envLF (z, l, v[pDepth] * 0.01, v[pLen] / pctPerLF, v[pFade] * msq);
    };
    if (in.doLevel)
    {
        // il rapporto basso/sub scelto dall'utente resta: si muovono insieme
        const double relS = hasB && hasS ? in.cur[SUB][pGain] - in.cur[BASS][pGain] : 0.0;
        Vec b = shaped (BASS, false), s = shaped (SUB, false); const double gs = db2g (relS); for (auto& v : s) v *= gs;
        const Vec k = shaped (KICK, false); const auto lv = levels (hasK ? &k : nullptr, sumBS (b, s), sq, o, T, J);
        Vec act; for (int j = 0; j < 4; ++j) if (lv.active[j] && ! (hasK && j == 0)) act.push_back (dB10 (lv.step[j]));
        if (! act.empty())
        {
            const double med = median (act);
            for (int j = 0; j < 4; ++j)
            {
                const double t = lv.active[j] && ! (hasK && j == 0) ? std::clamp (med - dB10 (lv.step[j]), -5.0, 5.0) : 0.0;
                const float tq = (float) (std::abs (t) < 0.15 ? 0.0 : std::round (t * 10.0) / 10.0);
                if (hasB) vB[pSt1 + j] = tq;
                if (hasS) vS[pSt1 + j] = tq;
            }
            if (hasK && lv.kick > 1e-9)
            {
                // si abbassa sempre quello troppo forte: nessun picco nuovo
                const double want = med - (dB10 (lv.kick) + in.targetDb), diff = std::clamp (want, -6.0, 6.0);
                if (std::abs (want) > 6.5) R.notes.push_back (std::string (want > 0 ? "Basso" : "Cassa") + " piu' forte di " + std::to_string ((int) std::lround (std::abs (want))) + " dB sulle basse: ho corretto 6 dB, il resto regolalo tu.");
                const float down = (float) (std::round (-std::abs (diff) * 10.0) / 10.0), z = 0.0f;
                vK[pGain] = diff < 0 ? down : z;
                const float bg = diff > 0 ? down : z; float bb = bg, ss = bg;
                if (relS > 0) bb = (float) (bg - relS); else ss = (float) (bg + relS);
                // con relS != 0 il riferimento sopra era "basso a 0 dB, sub a relS"
                if (relS > 0) vK[pGain] = (float) (vK[pGain] - relS);
                if (hasB) vB[pGain] = bb;
                if (hasS) vS[pGain] = hasB ? ss : bg;
            }
        }
    }

    // ---- 9. rifinitura della coda: dove e quanto deve sfumare la cassa
    if (in.doTail && needTail)
    {
        const Vec bs = sumBS (shaped (BASS, true), shaped (SUB, true)); Vec kr = q[KICK]; const double gk = db2g (vK[pGain]);
        for (auto& v : kr) v *= gk;
        Energy e (bs, (int) T); Vec c; for (double x : o) c.push_back (e.maxIn (x + J + 0.5 * T, x + J + stq - 0.25 * T)); const double lvB = std::max (median (c), 1e-12), refPre = preLevel (kr);
        double best = 1e30, dip, bump; const double oldPk = Kpk; Kpk *= gk * gk;
        for (double f : { 5.0, 8.0, 11.0, 15.0 }) for (double xo : { 0.0, 0.25, 0.5, 0.75, 1.0 })
        {
            const double F = f * msq, len = J + xo * F; const double jc = junctionCost (envLF (kr, KICK, 1.0, len, F), bs, refPre, lvB, dip, bump) + 0.15 * xo;
            if (jc < best) { best = jc; vK[pLen] = (float) (len * pctPerLF); vK[pFade] = (float) f; }
        }
        Kpk = oldPk;
    }
    vK[pLen] = std::clamp (vK[pLen], 20.0f, 400.0f); vB[pLen] = std::clamp (vB[pLen], 20.0f, 400.0f); vS[pLen] = std::clamp (vS[pLen], 20.0f, 400.0f);

    // ---- 10. verifica con il motore vero, prima e dopo
    auto verify = [&] (const std::array<LaneVals, NLANES>& vals, double ph)
    {
        const Sim s = simulate (w, pre, vals, ph, R.pdc, R.fader); std::array<Vec, NLANES> l; std::array<const Vec*, NLANES> p {};
        for (int i = 0; i < NLANES; ++i) if (w.has[(size_t) i]) { l[(size_t) i] = lowBandD (s.lane[(size_t) i], sr); p[(size_t) i] = &l[(size_t) i]; }
        return measureLF (p, r, sq, o, in.targetDb, fB);
    };
    R.before = verify (in.cur, in.phi); R.after = verify (R.val, R.phi);
    R.ok = true;
    if (R.after.fit() + 0.5 < R.before.fit())
    {
        R.val = in.cur; R.after = verify (in.cur, R.phi);
        R.notes.push_back ("Era gia' a posto: non ho cambiato nulla.");
    }

    // ---- 11. segnalazioni utili
    if (hasK)
    {
        const double dur = std::min (J + 1.5 * T, sq * 0.9), a0 = std::max (0.025 * r, J - T);
        for (double x : o) segK.push_back ({ x + a0, x + dur });
        R.freq[KICK] = fundamental (q[KICK], r, segK);
        const double fk = R.freq[KICK];
        if (in.linked && fk > 0)
        {
            double cents = 1200.0 * std::log2 (fk / fB); cents -= 1200.0 * std::round (cents / 1200.0);
            if (std::abs (cents) > 150) R.notes.push_back ("Intonazione: coda cassa ~" + std::to_string ((int) std::lround (fk)) + " Hz (" + noteName (fk) + "), basso ~" + std::to_string ((int) std::lround (fB)) + " Hz (" + noteName (fB) + "). Intona la cassa sul basso per un aggancio stabile.");
        }
    }
    const double coh = std::min (hasB ? R.coher[BASS] : 1.0, hasS ? R.coher[SUB] : 1.0);
    if (in.linked && coh < 0.55)
        R.notes.push_back ("La fase di basso/sub cambia da un quarto all'altro (ripetibilita' " + std::to_string ((int) (coh * 100)) + "%). Se le note sono uguali, attiva retrigger/phase reset nel synth: nessun plugin puo' fissare una fase che cambia a ogni nota.");
    if (! in.linked) R.notes.push_back ("Solo gruppo: correggo volumi e giunzione. Per la fase tra cassa, basso e sub aggiungi gli slave sulle tracce.");
    return R;
}
} // namespace psy
