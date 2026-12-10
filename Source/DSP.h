// ============================================================================
// VintageRack DSP core (C++) — line-by-line port of web/dsp.js
//   Pre73  : Class-A mic-pre + inductor EQ (Classic / Classic+)
//   Fet76  : FET compressor (Early / Low-noise / Late)
//   Opto3A : solid-state opto leveler
// No JUCE dependency, so it can be unit-tested on its own.
// ============================================================================
#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <vector>
#include <tuple>
#include <cstdint>

namespace vr
{
constexpr double kPi = 3.14159265358979323846;
inline double dbToLin (double d) { return std::pow (10.0, d / 20.0); }
inline double linToDb (double l) { return 20.0 * std::log10 (std::max (l, 1e-9)); }
template <typename T> inline T clampv (T v, T a, T b) { return std::min (b, std::max (a, v)); }

// ----------------------------------------------------------------- specs
namespace spec
{
    // index 0 = OFF where applicable
    inline const std::array<double, 5> hpf      { 0, 50, 80, 160, 300 };
    inline const std::array<double, 4> low      { 35, 60, 110, 220 };
    inline const std::array<double, 6> mid      { 360, 700, 1600, 3200, 4800, 7200 };
    inline const std::array<double, 3> highPlus { 10000, 12000, 16000 };
    constexpr double highClassic = 12000;
    inline const std::array<double, 5> lpfPlus  { 0, 18000, 10000, 8000, 6000 };
    // continuous ("無段階") ranges
    constexpr double contHpf[2] { 10, 600 }, contLow[2] { 20, 500 }, contMid[2] { 150, 10000 }, contHigh[2] { 3000, 20000 },
                     contLpf[2] { 2000, 22000 }, contSc[2] { 500, 10000 };
    constexpr double hpfOffBelow = 16, lpfOffAbove = 21000;
    inline int micGainDb  (int step) { return 20 + 5 * clampv (step, 0, 12); }   // 20..80
    inline int lineGainDb (int step) { return -10 + 5 * clampv (step, 0, 6); }   // -10..+20
    // Tube Pre / EQ
    inline const std::array<double, 5> gain610 { -10, -5, 0, 5, 10 };
    inline const std::array<double, 3> low610 { 70, 100, 200 }, high610 { 4500, 7000, 10000 };
    constexpr double low610Console = 100, high610Console = 10000;
    inline const std::array<double, 11> steps610 { -9, -6, -4.5, -3, -1.5, 0, 1.5, 3, 4.5, 6, 9 };
    inline double step610 (double db) { size_t bi = 0; for (size_t i = 0; i < steps610.size(); ++i) if (std::abs (steps610[i] - db) < std::abs (steps610[bi] - db)) bi = i; return steps610[bi]; }
    inline int step610Index (double db) { size_t bi = 0; for (size_t i = 0; i < steps610.size(); ++i) if (std::abs (steps610[i] - db) < std::abs (steps610[bi] - db)) bi = i; return (int) bi; }
    inline double levelDb610 (double lv) { return 4 * (lv - 7); }     // LEVEL 0..10: 7 = unity
}

// ----------------------------------------------------------------- biquad
struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

inline Coefs peak (double fs, double f, double q, double g)
{
    const double A = std::pow (10.0, g / 40), w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al / A;
    return { (1 + al * A) / a0, -2 * c / a0, (1 - al * A) / a0, -2 * c / a0, (1 - al / A) / a0 };
}
inline Coefs lowShelf (double fs, double f, double q, double g)
{
    const double A = std::pow (10.0, g / 40), w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), s = 2 * std::sqrt (A) * al;
    const double a0 = (A + 1) + (A - 1) * c + s;
    return { A * ((A + 1) - (A - 1) * c + s) / a0, 2 * A * ((A - 1) - (A + 1) * c) / a0, A * ((A + 1) - (A - 1) * c - s) / a0,
             -2 * ((A - 1) + (A + 1) * c) / a0, ((A + 1) + (A - 1) * c - s) / a0 };
}
inline Coefs highShelf (double fs, double f, double q, double g)
{
    const double A = std::pow (10.0, g / 40), w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), s = 2 * std::sqrt (A) * al;
    const double a0 = (A + 1) - (A - 1) * c + s;
    return { A * ((A + 1) + (A - 1) * c + s) / a0, -2 * A * ((A - 1) + (A + 1) * c) / a0, A * ((A + 1) + (A - 1) * c - s) / a0,
             2 * ((A - 1) - (A + 1) * c) / a0, ((A + 1) - (A - 1) * c - s) / a0 };
}
inline Coefs hp2 (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    return { (1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0, -2 * c / a0, (1 - al) / a0 };
}
inline Coefs lp2 (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    return { (1 - c) / 2 / a0, (1 - c) / a0, (1 - c) / 2 / a0, -2 * c / a0, (1 - al) / a0 };
}
inline Coefs hp1 (double fs, double f) { const double k = std::tan (kPi * f / fs), a0 = k + 1; return { 1 / a0, -1 / a0, 0, (k - 1) / a0, 0 }; }
inline Coefs lp1 (double fs, double f) { const double k = std::tan (kPi * f / fs), a0 = k + 1; return { k / a0, k / a0, 0, (k - 1) / a0, 0 }; }

inline double magDb (const Coefs& c, double fs, double f)
{
    const double w = 2 * kPi * f / fs;
    const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
    const double nr = c.b0 + c.b1 * cr + c.b2 * c2r, ni = c.b1 * ci + c.b2 * c2i;
    const double dr = 1 + c.a1 * cr + c.a2 * c2r, di = c.a1 * ci + c.a2 * c2i;
    return 10 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di) + 1e-30);
}

struct Biquad
{
    Coefs c; double z1 = 0, z2 = 0;
    inline double process (double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

struct DCBlock
{
    double R = 0.999, x1 = 0, y1 = 0;
    void prepare (double fs) { R = 1 - 2 * kPi * 5 / fs; x1 = y1 = 0; }
    inline double process (double x) noexcept { const double y = x - x1 + R * y1; x1 = x; y1 = y; return y; }
};

inline double sat (double x, double ceil, double bias) noexcept
{
    const double u = x / ceil, tb = std::tanh (bias);
    return ceil * (std::tanh (u + bias) - tb) / (1 - tb * tb);
}
inline double coef (double ms, double fs) { return std::exp (-1.0 / (std::max (ms, 0.001) * 0.001 * fs)); }

// ================================================================= circuit components ("CIRCUIT" panel)
// Transformer: fc/lf = how strongly low frequencies drive the core, d = core drive, ceil/b = clip & asymmetry.
// Response fields = small-signal frequency fingerprint. Modeled tendencies, not measurements. Mirrors web/dsp.js.
namespace circuit
{
    struct X { double fc, lf, d, ceil, b; };
    struct In73  { const char* name; X x; double hp, bumpF, bumpG, hsF, hsG; };
    struct Amp73 { const char* name; double b, ceil, floor; };
    struct Out73 { const char* name; X x; double hsF, hsG; };
    inline const In73 in73[4] = {
        { "Vintage (nickel core)", { 90, 1.0, 0.7, 1.8, 0.10 }, 12, 60, 0.9, 17000, -0.8 },
        { "Mid-era",            { 90, 0.75, 0.57, 2.1, 0.08 }, 10, 60, 0.7, 18000, -0.6 },
        { "Modern reissue", { 100, 0.6, 0.48, 2.4, 0.06 }, 10, 70, 0.5, 19000, -0.4 },
        { "Transformerless",    { 100, 0, 0.001, 3, 0 }, 5, 60, 0, 20000, 0 } };
    inline const Amp73 amp73[3] = {
        { "Vintage NOS transistors", 0.14, 1.0, -92 }, { "Current transistors", 0.10, 1.1, -96 }, { "Modern low-noise", 0.05, 1.3, -104 } };
    inline const Out73 out73[3] = {
        { "Vintage output",   { 120, 0.5, 0.53, 2.7, 0.04 }, 16000, -0.5 },
        { "Modern reissue", { 120, 0.4, 0.44, 3.3, 0.03 }, 18000, -0.3 },
        { "Transformerless",    { 120, 0, 0.001, 4, 0 }, 20000, 0 } };

    // FET comp: index 0 = "Model standard" (resolved from the selected model through std76)
    struct Fet   { const char* name; double thd, bias; };
    struct In76  { const char* name; X x; double hp, lsF, lsG, pkF, pkG, hsF, hsG; };
    struct Out76 { const char* name; double ceil, b, floor; bool hasX; X x; double pkF, pkG, hsF, hsG, lsG; };
    inline const Fet fet76[5] = { { "Model standard", 1, 1 },
        { "Early FET (original)", 1.0, 1.0 }, { "Later FET", 0.7, 0.6 }, { "NOS unselected (rough)", 1.8, 1.6 }, { "Selected low-distortion", 0.4, 0.4 } };
    inline const In76 in76[4] = { { "Model standard", { 0, 0, 0, 1, 0 }, 0, 0, 0, 0, 0, 0, 0 },
        { "Nickel core (vintage)", { 80, 1.0, 0.62, 1.95, 0.08 }, 15, 45, 0.6, 3000, 0, 11000, -1.2 },
        { "Steel core",            { 90, 0.7, 0.48, 2.4, 0.05 }, 12, 45, 0, 3000, 0.3, 15000, -0.6 },
        { "Transformerless",       { 90, 0, 0.001, 3, 0 }, 6, 45, 0, 3000, 0, 20000, 0 } };
    inline const Out76 out76[4] = { { "Model standard", 1, 1, -88, false, { 0, 0, 0, 1, 0 }, 0, 0, 0, 0, 0 },
        { "Class-A + transformer",   1.0, 1.0, -88, true,  { 120, 0.5, 0.44, 3.0, 0.04 }, 5000, 0, 16000, -0.3, 0 },
        { "Class-A transformerless", 1.15, 0.8, -92, false, { 0, 0, 0, 1, 0 }, 5000, 0.6, 16000, 0, 0 },
        { "Hot-rodded (high gain)",  0.8, 1.6, -84, true,  { 120, 0.65, 0.57, 2.7, 0.06 }, 5000, 0, 14000, -0.8, 0.4 } };
    inline const int std76[3][3] = { { 1, 1, 1 }, { 1, 2, 1 }, { 2, 2, 2 } };   // [revision] → fet, inX, out

    struct Cell  { const char* name; double atk, rel, slow; };
    struct Amp3A { const char* name; double ceil, b, pkG, floor; };
    struct Out3A { const char* name; X x; double hp, lsG, hsF, hsG; };
    inline const Cell cell3a[3] = { { "Opto cell (new)", 1.0, 1.0, 1.0 }, { "Opto cell (aged)", 1.3, 1.4, 1.8 }, { "Fast cell (modified)", 0.6, 0.6, 0.6 } };
    inline const Amp3A amp3a[2] = { { "Discrete Class-A (original)", 1.8, 0.05, 0.8, -94 }, { "Later IC amp", 2.4, 0.02, 0.3, -100 } };
    inline const Out3A out3a[3] = {
        { "Original transformer", { 110, 0.9, 1.1, 3.0, 0.04 }, 18, -0.4, 14000, -0.8 },
        { "Current transformer",  { 110, 0.7, 0.85, 3.6, 0.03 }, 15, -0.2, 16000, -0.5 },
        { "Transformerless",      { 110, 0, 0.001, 4, 0 }, 5, 0, 20000, 0 } };

    // Tube Pre / EQ
    struct TubeStage { const char* name; double ceil, b, floor; };
    inline const TubeStage tube610[3] = { { "12AX7 (NOS)", 1.0, 0.15, -90 }, { "12AX7 (current)", 1.08, 0.12, -92 }, { "5751 (lower gain)", 1.25, 0.08, -95 } };
    inline const In73 in610[3] = {
        { "Vintage input transformer", { 80, 1.0, 0.65, 1.9, 0.08 }, 14, 80, 0.6, 16000, -0.8 },
        { "Current production",        { 90, 0.7, 0.5, 2.3, 0.06 }, 10, 80, 0.4, 18000, -0.5 },
        { "Transformerless",           { 90, 0, 0.001, 3, 0 }, 5, 80, 0, 20000, 0 } };
    inline const Out73 out610[3] = {
        { "Vintage output transformer", { 110, 0.6, 0.6, 2.6, 0.05 }, 15000, -0.7 },
        { "Current production",         { 120, 0.45, 0.45, 3.1, 0.04 }, 17000, -0.4 },
        { "Transformerless",            { 120, 0, 0.001, 4, 0 }, 20000, 0 } };
    // Tube opto compressor
    struct TubeOut { const char* name; double ceil, b, pkG, floor; };
    inline const Cell cell2a[3] = { { "T4 cell (new)", 1.0, 1.0, 1.0 }, { "T4 cell (aged)", 1.25, 1.3, 1.6 }, { "T4 cell (fast, modified)", 0.7, 0.7, 0.5 } };
    inline const TubeOut tube2a[3] = { { "12AX7 + 12BH7 (original)", 1.5, 0.16, 0.5, -90 }, { "Current production tubes", 1.7, 0.12, 0.3, -93 }, { "Solid-state output (mod)", 2.2, 0.04, 0, -98 } };
    inline const Out3A out2a[3] = {
        { "Original transformer", { 100, 1.0, 1.0, 2.8, 0.05 }, 16, 0.4, 13000, -1.0 },
        { "Current transformer",  { 110, 0.75, 0.8, 3.3, 0.04 }, 14, 0.2, 15000, -0.6 },
        { "Transformerless",      { 110, 0, 0.001, 4, 0 }, 5, 0, 20000, 0 } };
    // OTA pedal compressor
    struct OtaCell { const char* name; double ceil, b, floor, k; };
    struct OtaBuf  { const char* name; double ceil, pkF, pkG, hsF, hsG; };
    inline const OtaCell ota[3] = { { "OTA 3080 (vintage)", 1.6, 0.04, -84, 1.0 }, { "OTA 3080 (later)", 1.8, 0.03, -86, 0.9 }, { "OTA 13700 (modern)", 2.2, 0.015, -90, 0.8 } };
    inline const OtaBuf otaBuf[2] = { { "Transistor buffer (original)", 1.4, 900, 0.8, 6000, -1.5 }, { "Op-amp buffer (modern)", 2.5, 900, 0, 12000, -0.4 } };
}

// fixed-capacity biquad cascade (no allocation on the audio thread)
template <size_t N> struct Cascade
{
    std::array<Biquad, N> s; int n = 0;
    void set (const std::vector<Coefs>& c)
    {
        const int m = (int) std::min (c.size(), N);
        for (int k = n; k < m; ++k) s[(size_t) k].reset();   // sections added back start clean (as in the JS version)
        n = m; for (int k = 0; k < n; ++k) s[(size_t) k].c = c[(size_t) k];
    }
    inline double process (double x) noexcept { for (int k = 0; k < n; ++k) x = s[(size_t) k].process (x); return x; }
    void reset() { for (auto& b : s) b.reset(); }
};

// Transformer core: LF-weighted saturation, unity gain at small signal. IRON 0..200 % (progressive, squared).
struct Xfmr
{
    double l = 0, a = 0, lf = 0, d = 1, ceil = 1, b = 0; bool on = false;
    void set (const circuit::X* x, double fs, double iron, double ceilScale)
    {
        on = x != nullptr && x->d > 0.01 && iron > 0;
        if (! on) return;
        a = 1 - std::exp (-2 * kPi * x->fc / fs); lf = x->lf;
        d = std::max (x->d * std::pow (iron, 2.0), 1e-3); ceil = x->ceil * ceilScale; b = x->b;
    }
    inline double process (double x) noexcept
    {
        if (! on) return x;
        l += a * (x - l);
        const double u = x + lf * l;
        return x + (sat (u * d, ceil, b) / d - u);
    }
    void reset() { l = 0; }
};

// Hiss + 50 Hz mains hum (odd harmonics). Deterministic LCG, identical to the JS version.
struct Noise
{
    uint32_t s = 1; double n = 0, ph = 0, a = 0, dph = 0, hiss = 0, hum = 0;
    void prepare (double fs, uint32_t seed) { s = seed; n = ph = 0; a = 1 - std::exp (-2 * kPi * 6000 / fs); dph = 2 * kPi * 50 / fs; }
    void set (double levelDb, bool on)
    {
        if (! on) { hiss = hum = 0; return; }
        const double norm = 0.57735 * std::sqrt (a / (2 - a));
        hiss = dbToLin (levelDb) / norm; hum = dbToLin (levelDb - 10);
    }
    inline double next() noexcept
    {
        if (hiss == 0) return 0;
        s = s * 1664525u + 1013904223u;
        const double w = (double) (s >> 8) / 16777216.0 * 2 - 1;
        n += a * (w - n);
        ph += dph; if (ph > 2 * kPi) ph -= 2 * kPi;
        return n * hiss + hum * (std::sin (ph) + 0.5 * std::sin (3 * ph) + 0.25 * std::sin (5 * ph));
    }
};
inline double noiseDb (double floor, double noise, double age) { return floor + (noise - 50) * 0.4 + 6 * age; }

// ================================================================= Pre / EQ
struct Pre73Params
{
    int variant = 0;          // 0 = Classic, 1 = Classic+ (Hi-Q, LPF, 3 HF points)
    bool mic = false;
    int gainDb = 0;           // actual front-panel dB (mic 20..80, line -10..20)
    int hpf = 0, lowFreq = 1, midFreq = 2, highFreq = 1, lpf = 0;
    double lowGain = 0, midGain = 0, highGain = 0, output = 0;
    bool hiQ = false, eqIn = true, phase = false;
    bool analog = true, cont = false;
    double hpfC = 80, lowC = 60, midC = 1600, highC = 12000, lpfC = 22000;   // continuous-mode frequencies
    int inX = 0, amp = 0, outX = 0;                                          // circuit
    double bias = 0, headroom = 24, iron = 100, age = 0, noise = 0;
    auto tie() const { return std::tie (variant, mic, gainDb, hpf, lowFreq, midFreq, highFreq, lpf, lowGain, midGain, highGain, output, hiQ, eqIn, phase,
                                        analog, cont, hpfC, lowC, midC, highC, lpfC, inX, amp, outX, bias, headroom, iron, age, noise); }
    bool operator== (const Pre73Params& o) const { return tie() == o.tie(); }
    bool operator!= (const Pre73Params& o) const { return ! (*this == o); }
    bool isPlus() const { return variant == 1; }
    double hpfHz()  const { if (cont) return hpfC < spec::hpfOffBelow ? 0.0 : hpfC; return spec::hpf[(size_t) clampv (hpf, 0, 4)]; }
    double lowHz()  const { return cont ? lowC : spec::low[(size_t) clampv (lowFreq, 0, 3)]; }
    double midHz()  const { return cont ? midC : spec::mid[(size_t) clampv (midFreq, 0, 5)]; }
    double highHz() const { if (cont) return highC; return isPlus() ? spec::highPlus[(size_t) clampv (highFreq, 0, 2)] : spec::highClassic; }
    double lpfHz()  const { if (! isPlus()) return 0.0; if (cont) return lpfC >= spec::lpfOffAbove ? 0.0 : lpfC; return spec::lpfPlus[(size_t) clampv (lpf, 0, 4)]; }
};

enum Band { kHPF = 0, kLow, kMid, kHigh, kLPF, kNumBands };
struct BandDesign { std::vector<Coefs> secs; double freq = 0; };

// skew: component-tolerance factor applied to every band frequency (AGE, right channel)
inline std::array<BandDesign, kNumBands> design73 (const Pre73Params& p, double fs, double skew = 1.0)
{
    std::array<BandDesign, kNumBands> b;
    const double ny = fs * 0.45;
    const double fH = p.hpfHz() * skew, fL = p.lowHz() * skew, fM = p.midHz() * skew, fHi = p.highHz() * skew, fLp = p.lpfHz() * skew;
    if (fH > 0) { b[kHPF].freq = fH; b[kHPF].secs = { hp1 (fs, fH), hp2 (fs, fH, 1.0) }; }
    b[kLow].freq = fL;
    if (std::abs (p.lowGain) > 0.01) b[kLow].secs = { lowShelf (fs, fL, 0.9, p.lowGain) };
    double mg = p.midGain;
    if (p.isPlus() && ! p.hiQ) mg = clampv (mg, -12.0, 12.0);
    const double q = (p.isPlus() && p.hiQ) ? 2.0 + 0.05 * std::abs (mg) : 0.55 + 0.035 * std::abs (mg);
    b[kMid].freq = fM;
    if (std::abs (mg) > 0.01) b[kMid].secs = { peak (fs, fM, q, mg) };
    b[kHigh].freq = fHi;
    if (std::abs (p.highGain) > 0.01) b[kHigh].secs = { highShelf (fs, std::min (fHi, ny), 0.55, p.highGain) };
    if (fLp > 0) { const double f = std::min (fLp, ny); b[kLPF].freq = fLp; b[kLPF].secs = { lp1 (fs, f), lp2 (fs, f, 1.0) }; }
    return b;
}

// ================================================================= FET / Opto parameter structs
struct Fet76Params
{
    int variant = 1;              // 0 Early (Blue), 1 Low-noise (Black), 2 Late (Silver)
    double input = 6, output = 0, attack = 3, release = 5;
    int ratio = 0;                // 0..3 = 4/8/12/20, 4 = ALL, 5 = OFF
    bool analog = true;
    int mode = 0;                 // 0 SINGLE, 1 DUAL, 2 SUSTAIN
    bool scHpf = false;           // side-chain bass filter
    double dry = 0;               // parallel: dry level 0..100 %
    int fet = 0, inX = 0, out = 0;                                           // circuit (0 = revision standard)
    double bias = 0, headroom = 24, detector = 50, iron = 100, age = 0, noise = 0;
    auto tie() const { return std::tie (variant, input, output, attack, release, ratio, analog, mode, scHpf, dry, fet, inX, out, bias, headroom, detector, iron, age, noise); }
    bool operator== (const Fet76Params& o) const { return tie() == o.tie(); }
    bool operator!= (const Fet76Params& o) const { return ! (*this == o); }
    int fetIdx() const { return fet > 0 ? clampv (fet, 1, 4) : circuit::std76[clampv (variant, 0, 2)][0]; }
    int inIdx()  const { return inX > 0 ? clampv (inX, 1, 3) : circuit::std76[clampv (variant, 0, 2)][1]; }
    int outIdx() const { return out > 0 ? clampv (out, 1, 3) : circuit::std76[clampv (variant, 0, 2)][2]; }
};
struct Opto3AParams
{
    double peak = 40, gain = 50, hf = 0, scHz = 2500;
    bool limit = false, analog = true, cont = false;
    int cell = 0, amp = 0, outX = 0;                                         // circuit
    double memory = 50, headroom = 24, iron = 100, age = 0, noise = 0;
    double scFreq() const { return cont ? scHz : 2500.0; }
    auto tie() const { return std::tie (peak, gain, hf, scHz, limit, analog, cont, cell, amp, outX, memory, headroom, iron, age, noise); }
    bool operator== (const Opto3AParams& o) const { return tie() == o.tie(); }
    bool operator!= (const Opto3AParams& o) const { return ! (*this == o); }
};
inline Coefs design3aSC (const Opto3AParams& p, double fs) { return highShelf (fs, std::min (p.scFreq(), fs * 0.45), 0.6, p.hf / 100.0 * 10.0); }

// ================================================================= Tube Pre / EQ, Tube opto, OTA pedal comp parameters
struct Tube610Params
{
    int variant = 1;              // 0 Console (100 Hz / 10 kHz), 1 Deluxe (3-point shelves)
    int input = 1, imp = 0, gain = 2;   // input 0 MIC / 1 LINE / 2 HI-Z; imp 0 = 500 Ω / 47 kΩ, 1 = 2 kΩ / 2.2 MΩ; gain = switch index (−10..+10 dB)
    double level = 7;
    int lowFreq = 1; double lowGain = 0; int highFreq = 2; double highGain = 0;   // shelf gains in dB (stepped)
    bool eqIn = true, phase = false;
    double output = 0;
    bool analog = true;
    int tube = 0, inX = 0, outX = 0;
    double bias = 0, headroom = 24, iron = 100, age = 0, noise = 0;
    auto tie() const { return std::tie (variant, input, imp, gain, level, lowFreq, lowGain, highFreq, highGain, eqIn, phase, output, analog, tube, inX, outX, bias, headroom, iron, age, noise); }
    bool operator== (const Tube610Params& o) const { return tie() == o.tie(); }
    bool operator!= (const Tube610Params& o) const { return ! (*this == o); }
    double lowHz()  const { return variant == 0 ? spec::low610Console  : spec::low610[(size_t) clampv (lowFreq, 0, 2)]; }
    double highHz() const { return variant == 0 ? spec::high610Console : spec::high610[(size_t) clampv (highFreq, 0, 2)]; }
};
struct Opto2AParams
{
    int variant = 1;              // 0 Early (slowest), 1 Mid-60s, 2 Late-60s (faster)
    double peak = 40, gain = 50;
    bool limit = false, rel = false;   // rel: FAST release
    double emph = 0, dry = 0;
    bool analog = true;
    int cell = 0, tube = 0, outX = 0;
    double memory = 50, bias = 0, headroom = 24, iron = 100, age = 0, noise = 0;
    auto tie() const { return std::tie (variant, peak, gain, limit, rel, emph, dry, analog, cell, tube, outX, memory, bias, headroom, iron, age, noise); }
    bool operator== (const Opto2AParams& o) const { return tie() == o.tie(); }
    bool operator!= (const Opto2AParams& o) const { return ! (*this == o); }
};
struct OtaParams
{
    double sens = 50, output = 0;
    bool attack = false;          // FAST attack
    double tone = 50, dry = 0;
    bool analog = true;
    int ota = 0, buf = 0;
    double bias = 0, headroom = 24, age = 0, noise = 0;
    auto tie() const { return std::tie (sens, output, attack, tone, dry, analog, ota, buf, bias, headroom, age, noise); }
    bool operator== (const OtaParams& o) const { return tie() == o.tie(); }
    bool operator!= (const OtaParams& o) const { return ! (*this == o); }
};
// input loading: MIC 500 Ω / 2 kΩ, HI-Z 47 kΩ / 2.2 MΩ (LINE: none)
inline std::vector<Coefs> designImp610 (const Tube610Params& p, double fs)
{
    if (p.input == 0) return p.imp ? std::vector<Coefs> { peak (fs, 5000, 0.7, 0.6) } : std::vector<Coefs> { lowShelf (fs, 150, 0.7, 0.8), highShelf (fs, std::min (9000.0, fs * 0.45), 0.6, -1.2) };
    if (p.input == 2) return p.imp ? std::vector<Coefs> { peak (fs, 4200, 1.2, 1.8) } : std::vector<Coefs> { highShelf (fs, 3500, 0.6, -2.5) };
    return {};
}
enum Band610 { k610Imp = 0, k610Low, k610High, k610NumBands };
inline std::array<BandDesign, k610NumBands> design610 (const Tube610Params& p, double fs, double skew = 1.0)
{
    std::array<BandDesign, k610NumBands> b;
    const double lg = spec::step610 (p.lowGain), hg = spec::step610 (p.highGain), fL = p.lowHz() * skew, fH = p.highHz() * skew;
    b[k610Imp].secs = designImp610 (p, fs);
    b[k610Low].freq = fL;  if (std::abs (lg) > 0.01) b[k610Low].secs = { lowShelf (fs, fL, 0.5, lg) };
    b[k610High].freq = fH; if (std::abs (hg) > 0.01) b[k610High].secs = { highShelf (fs, std::min (fH, fs * 0.45), 0.5, hg) };
    return b;
}
inline Coefs designTone (const OtaParams& p, double fs) { const double g = (p.tone - 50) / 50 * 6; return std::abs (g) > 0.01 ? highShelf (fs, std::min (2500.0, fs * 0.45), 0.6, g) : Coefs(); }
inline Coefs design2aSC (const Opto2AParams& p, double fs) { return highShelf (fs, std::min (3000.0, fs * 0.45), 0.6, p.emph / 100.0 * 10.0); }

// ----------------------------------------------------------------- analog coloration (small-signal)
inline std::vector<Coefs> analogTail (std::vector<Coefs> s, double age, double fs)
{
    if (age > 0) s.push_back (highShelf (fs, std::min (9000.0, fs * 0.45), 0.6, -1.5 * age));   // aged caps / tired iron
    return s;
}
inline std::vector<Coefs> designAnalog (const Pre73Params& p, double fs)
{
    if (! p.analog) return {};
    using namespace circuit;
    const auto& X = in73[clampv (p.inX, 0, 3)]; const auto& O = out73[clampv (p.outX, 0, 2)];
    auto hs = [fs] (double f, double q, double g) { return highShelf (fs, std::min (f, fs * 0.45), q, g); };
    std::vector<Coefs> s { hp1 (fs, X.hp) };
    if (X.bumpG != 0) s.push_back (peak (fs, X.bumpF, 0.8, X.bumpG));
    if (X.hsG != 0) s.push_back (hs (X.hsF, 0.5, X.hsG));
    if (O.hsG != 0) s.push_back (hs (O.hsF, 0.5, O.hsG));
    return analogTail (s, p.age / 100.0, fs);
}
inline std::vector<Coefs> designAnalog (const Fet76Params& p, double fs)
{
    if (! p.analog) return {};
    using namespace circuit;
    const auto& X = in76[p.inIdx()]; const auto& O = out76[p.outIdx()];
    auto hs = [fs] (double f, double q, double g) { return highShelf (fs, std::min (f, fs * 0.45), q, g); };
    std::vector<Coefs> s { hp1 (fs, X.hp) };
    if (X.lsG != 0) s.push_back (lowShelf (fs, X.lsF, 0.7, X.lsG));
    if (X.pkG != 0) s.push_back (peak (fs, X.pkF, 0.6, X.pkG));
    if (X.hsG != 0) s.push_back (hs (X.hsF, 0.5, X.hsG));
    if (O.lsG != 0) s.push_back (lowShelf (fs, 100, 0.7, O.lsG));
    if (O.pkG != 0) s.push_back (peak (fs, O.pkF, 0.6, O.pkG));
    if (O.hsG != 0) s.push_back (hs (O.hsF, 0.5, O.hsG));
    return analogTail (s, p.age / 100.0, fs);
}
inline std::vector<Coefs> designAnalog (const Opto3AParams& p, double fs)
{
    if (! p.analog) return {};
    using namespace circuit;
    const auto& A = amp3a[clampv (p.amp, 0, 1)]; const auto& O = out3a[clampv (p.outX, 0, 2)];
    auto hs = [fs] (double f, double q, double g) { return highShelf (fs, std::min (f, fs * 0.45), q, g); };
    std::vector<Coefs> s { hp1 (fs, O.hp) };
    if (O.lsG != 0) s.push_back (lowShelf (fs, 80, 0.7, O.lsG));
    if (A.pkG != 0) s.push_back (peak (fs, 2200, 0.7, A.pkG));
    if (O.hsG != 0) s.push_back (hs (O.hsF, 0.5, O.hsG));
    return analogTail (s, p.age / 100.0, fs);
}

inline std::vector<Coefs> designAnalog (const Tube610Params& p, double fs)
{
    if (! p.analog) return {};
    using namespace circuit;
    const auto& X = in610[clampv (p.inX, 0, 2)]; const auto& O = out610[clampv (p.outX, 0, 2)];
    auto hs = [fs] (double f, double q, double g) { return highShelf (fs, std::min (f, fs * 0.45), q, g); };
    std::vector<Coefs> s { hp1 (fs, X.hp) };
    if (X.bumpG != 0) s.push_back (peak (fs, X.bumpF, 0.8, X.bumpG));
    if (X.hsG != 0) s.push_back (hs (X.hsF, 0.5, X.hsG));
    if (O.hsG != 0) s.push_back (hs (O.hsF, 0.5, O.hsG));
    return analogTail (s, p.age / 100.0, fs);
}
inline std::vector<Coefs> designAnalog (const Opto2AParams& p, double fs)
{
    if (! p.analog) return {};
    using namespace circuit;
    const auto& T = tube2a[clampv (p.tube, 0, 2)]; const auto& O = out2a[clampv (p.outX, 0, 2)];
    auto hs = [fs] (double f, double q, double g) { return highShelf (fs, std::min (f, fs * 0.45), q, g); };
    std::vector<Coefs> s { hp1 (fs, O.hp) };
    if (O.lsG != 0) s.push_back (lowShelf (fs, 90, 0.7, O.lsG));
    if (T.pkG != 0) s.push_back (peak (fs, 2800, 0.7, T.pkG));
    if (O.hsG != 0) s.push_back (hs (O.hsF, 0.5, O.hsG));
    return analogTail (s, p.age / 100.0, fs);
}
inline std::vector<Coefs> designAnalog (const OtaParams& p, double fs)
{
    if (! p.analog) return {};
    const auto& B = circuit::otaBuf[clampv (p.buf, 0, 1)];
    auto hs = [fs] (double f, double q, double g) { return highShelf (fs, std::min (f, fs * 0.45), q, g); };
    std::vector<Coefs> s { hp1 (fs, 12) };
    if (B.pkG != 0) s.push_back (peak (fs, B.pkF, 0.7, B.pkG));
    if (B.hsG != 0) s.push_back (hs (B.hsF, 0.5, B.hsG));
    return analogTail (s, p.age / 100.0, fs);
}

// ================================================================= Pre / EQ
class Pre73
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (size_t c = 0; c < 2; ++c) { auto& st = ch[c]; st.dc.prepare (fs); st.secs.reset(); st.inX.reset(); st.outX.reset(); st.noise.prepare (fs, 12345u + 777u * (uint32_t) c); }
        update();
    }
    void setParams (const Pre73Params& np) { if (np != p) { p = np; update(); } }
    const Pre73Params& params() const { return p; }

    void process (float* const* chans, int numCh, int n) noexcept
    {
        float pk = 0;
        for (int c = 0; c < numCh && c < 2; ++c)
        {
            auto& st = ch[(size_t) c]; float* buf = chans[c];
            for (int i = 0; i < n; ++i)
            {
                double x = buf[i] * inG;
                if (p.analog) { x = st.inX.process (x); x = sat (x, ampCeil, ampBias); }          // input transformer → Class-A amp
                x = st.secs.process (x);
                if (p.analog) { x = sat (x, outCeil, ampBias * 0.5); x = st.outX.process (x); x += st.noise.next(); }   // output amp → transformer
                x = st.dc.process (x) * outG;
                buf[i] = (float) x;
                pk = std::max (pk, (float) std::abs (x));
            }
        }
        outPeak = pk;
    }
    float outPeak = 0;
    float grMeter = 0;

private:
    void update()
    {
        using namespace circuit;
        const auto& X = in73[clampv (p.inX, 0, 3)]; const auto& A = amp73[clampv (p.amp, 0, 2)]; const auto& O = out73[clampv (p.outX, 0, 2)];
        const double age = p.age / 100, iron = p.iron / 100, V = std::pow (p.headroom / 24, 1.5), ceilAge = 1 - 0.25 * age;
        const auto ana = designAnalog (p, fs);
        for (size_t c = 0; c < 2; ++c)
        {
            auto& st = ch[c];
            const auto bands = design73 (p, fs, c ? 1 + 0.03 * age : 1.0);   // AGE: right channel drifts
            std::vector<Coefs> all = ana;
            for (int b = 0; b < kNumBands; ++b)
                if (p.eqIn || b == kHPF || b == kLPF)
                    for (auto& k : bands[(size_t) b].secs) all.push_back (k);
            st.secs.set (all);
            st.inX.set (&X.x, fs, iron, ceilAge); st.outX.set (&O.x, fs, iron, ceilAge);
            st.noise.set (noiseDb (A.floor, p.noise, age), p.analog && p.noise > 0);
        }
        ampCeil = 1.6 * A.ceil * V * ceilAge; outCeil = 2.2 * A.ceil * V * ceilAge;
        ampBias = A.b + p.bias / 100 * 0.25;
        const double g = p.mic ? p.gainDb - 50 : p.gainDb;     // mic: assume mic-level source (−50 dB re line)
        inG = dbToLin (g) * (p.phase ? -1.0 : 1.0);
        outG = dbToLin (p.output);
    }
    struct Chan { Cascade<12> secs; DCBlock dc; Xfmr inX, outX; Noise noise; };
    std::array<Chan, 2> ch;
    Pre73Params p;
    double fs = 48000, inG = 1, outG = 1, ampCeil = 1.6, outCeil = 2.2, ampBias = 0.14;
};

// ================================================================= FET compressor
// One unit (detector + FET gain cell + Class-A line amp). Fet76 runs one, or two in series (DUAL / SUSTAIN).
struct FetStageCfg { double input = 0, output = 0, attack = 3, release = 5; int ratio = 0; double drive = 1; };
inline int fetStages (const Fet76Params& p, FetStageCfg* st)
{
    const int m = p.mode, r = clampv (p.ratio, 0, 5);
    auto cl = [] (double x) { return clampv (x, 1.0, 7.0); };
    if (m == 1) { st[0] = { p.input, 0, p.attack, p.release, r, 1.6 }; st[1] = { p.input - 12, p.output, p.attack, p.release, r, 1.6 }; return 2; }
    if (m == 2) { st[0] = { p.input, 0, p.attack, cl (p.release + 1.5), r == 5 ? 5 : 3, 1 }; st[1] = { p.input - 6, p.output, cl (p.attack - 1), cl (p.release - 1), r == 5 ? 5 : 0, 1 }; return 2; }
    st[0] = { p.input, p.output, p.attack, p.release, r, 1 }; return 1;
}
class FetCore
{
public:
    struct Var { double atkScale, relScale, knee, thd, bias, thr; };
    static const Var& var (int i) { static const Var v[3] = { { 1.25, 1.1, 8, 0.10, 0.18, -17 }, { 1.0, 1.0, 6, 0.06, 0.10, -18 }, { 0.9, 0.9, 4, 0.035, 0.06, -19 } }; return v[clampv (i, 0, 2)]; }

    void prepare (double sampleRate, uint32_t seedL, uint32_t seedR)
    {
        fs = sampleRate; grDb = slow = 0;
        for (size_t c = 0; c < 2; ++c) { dc[c].prepare (fs); col[c].reset(); hp[c].reset(); inX[c].reset(); outX[c].reset(); noise[c].prepare (fs, c ? seedR : seedL); }
    }
    void configure (const Fet76Params& p, const FetStageCfg& st)
    {
        using namespace circuit;
        v = var (p.variant);
        const double ta = 0.8 * std::pow (0.02 / 0.8, (st.attack - 1) / 6) * v.atkScale;     // ms: 800 µs → 20 µs
        const double tr = 1100 * std::pow (50.0 / 1100, (st.release - 1) / 6) * v.relScale;  // ms: 1100 → 50
        const int ri = clampv (st.ratio, 0, 5);
        all = ri == 4; off = ri == 5;
        static const double ratios[6] = { 4, 8, 12, 20, 20, 4 };
        ratio = ratios[ri];
        knee = all ? 14 : v.knee * (ri == 0 ? 1.4 : 1);
        thr = v.thr + (all ? -2 : 0);
        aA = coef (all ? ta * 0.6 : ta, fs);
        trMs = all ? tr * 1.3 : tr;
        drive = st.drive;
        inG = dbToLin (st.input); outG = dbToLin (st.output);
        slowC = coef (400, fs);
        scHpf = p.scHpf; const auto h = hp2 (fs, 100, 0.707); hp[0].c = h; hp[1].c = h;
        const auto& F = fet76[p.fetIdx()]; const auto& X = in76[p.inIdx()]; const auto& O = out76[p.outIdx()];
        const double age = p.age / 100, iron = p.iron / 100, V = std::pow (p.headroom / 24, 1.5), ceilAge = 1 - 0.25 * age;
        fetThd = F.thd; fetBias = F.bias * (1 + p.bias / 100) * O.b;
        outCeil = 1.4 * O.ceil * V * ceilAge;
        pd = p.detector / 50;
        analog = p.analog;
        for (size_t c = 0; c < 2; ++c)
        {
            inX[c].set (&X.x, fs, iron, ceilAge); outX[c].set (O.hasX ? &O.x : nullptr, fs, iron, ceilAge);
            noise[c].set (noiseDb (O.floor, p.noise, age), p.analog && p.noise > 0);
        }
        const auto cc = designAnalog (p, fs); col[0].set (cc); col[1].set (cc);
    }
    double gain (double xDb) const
    {
        if (off) return 0;
        const double o = xDb - thr; double gr;
        if (2 * o < -knee) gr = 0;
        else if (2 * std::abs (o) <= knee) gr = (1 - 1 / ratio) * (o + knee / 2) * (o + knee / 2) / (2 * knee);
        else gr = (1 - 1 / ratio) * o;
        if (all && o > 0) gr += 0.35 * o;
        return gr;
    }
    // R may alias L (mono); returns the largest gain reduction in this block
    double process (float* L, float* R, int n, bool stereo) noexcept
    {
        double grMax = 0;
        for (int i = 0; i < n; ++i)
        {
            double l = L[i] * inG, r = R[i] * inG;
            if (analog) { l = inX[0].process (l); r = inX[1].process (r); }
            const double dl = scHpf ? hp[0].process (l) : l, dr = scHpf ? hp[1].process (r) : r;
            const double lvl = linToDb (std::max (std::abs (dl), std::abs (dr)));
            const double target = gain (lvl);
            slow = slowC * slow + (1 - slowC) * grDb;
            if (target > grDb) grDb = aA * grDb + (1 - aA) * target;
            else { const double ar = coef (trMs * (1 + pd * slow / 12), fs); grDb = ar * grDb + (1 - ar) * target; }
            const double g = dbToLin (-grDb);
            double yl = l * g, yr = r * g;
            if (analog)
            {
                const double dr2 = v.thd * fetThd * (1 + grDb / 6) * (all ? 2.2 : 1) * drive;
                const double b = v.bias * fetBias * (1 + grDb / 10);
                yl = sat (yl * (1 + dr2), outCeil, b) / (1 + dr2);
                yr = sat (yr * (1 + dr2), outCeil, b) / (1 + dr2);
                yl = col[0].process (outX[0].process (yl)) + noise[0].next();
                yr = col[1].process (outX[1].process (yr)) + noise[1].next();
            }
            yl = dc[0].process (yl) * outG; yr = dc[1].process (yr) * outG;
            L[i] = (float) yl; if (stereo) R[i] = (float) yr;
            grMax = std::max (grMax, grDb);
        }
        return grMax;
    }
private:
    Var v { 1, 1, 6, 0.06, 0.1, -18 };
    double fs = 48000, grDb = 0, slow = 0, ratio = 4, knee = 6, thr = -18, aA = 0, trMs = 100, inG = 1, outG = 1, slowC = 0, drive = 1;
    double fetThd = 1, fetBias = 1, outCeil = 1.4, pd = 1;
    bool all = false, off = false, scHpf = false, analog = true;
    DCBlock dc[2]; Cascade<8> col[2]; Biquad hp[2]; Xfmr inX[2], outX[2]; Noise noise[2];
};

// MODE: SINGLE = one unit; DUAL = two units in series, both driven harder; SUSTAIN = fast 20:1 into a smoother 4:1.
// DRY blends the unprocessed input (parallel compression).
class Fet76
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        a.prepare (fs, 23456u, 24233u); b.prepare (fs, 25111u, 26999u);
        update();
    }
    void setParams (const Fet76Params& np) { if (np != p) { p = np; update(); } }
    double gain (double xDb) const { return a.gain (xDb); }
    double inputDb() const { return p.input; }
    double curve (double xin) const
    {
        double gr = a.gain (xin + st[0].input);
        if (nStages > 1) gr += b.gain (xin + st[0].input - gr + st[1].input);
        return xin - gr;
    }
    void process (float* const* chans, int numCh, int n) noexcept
    {
        const bool stereo = numCh > 1;
        float* L = chans[0]; float* R = stereo ? chans[1] : chans[0];
        float pk = 0; double grMax = 0;
        for (int o = 0; o < n; o += 256)
        {
            const int k = std::min (256, n - o);
            float* l = L + o; float* r = R + o;
            if (dryG > 0) for (int i = 0; i < k; ++i) { dl[(size_t) i] = l[i]; dr[(size_t) i] = r[i]; }
            double g = a.process (l, r, k, stereo);
            if (nStages > 1) g += b.process (l, r, k, stereo);
            if (dryG > 0) for (int i = 0; i < k; ++i) { l[i] = (float) (l[i] + dryG * dl[(size_t) i]); if (stereo) r[i] = (float) (r[i] + dryG * dr[(size_t) i]); }
            for (int i = 0; i < k; ++i) pk = std::max (pk, std::max (std::abs (l[i]), std::abs (r[i])));
            grMax = std::max (grMax, g);
        }
        outPeak = pk; grMeter = (float) grMax;
    }
    float outPeak = 0, grMeter = 0;

private:
    void update()
    {
        nStages = fetStages (p, st.data());
        a.configure (p, st[0]); if (nStages > 1) b.configure (p, st[1]);
        dryG = p.dry / 100;
    }
    Fet76Params p;
    double fs = 48000, dryG = 0;
    std::array<FetStageCfg, 2> st {}; int nStages = 1;
    FetCore a, b;
    std::array<float, 256> dl {}, dr {};
};

// ================================================================= Opto leveler (solid-state)
class Opto3A
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; fast = slowS = mem = 0;
        for (size_t c = 0; c < 2; ++c) { sc[c].reset(); dc[c].prepare (fs); col[c].reset(); outX[c].reset(); noise[c].prepare (fs, c ? 35344u : 34567u); }
        update();
    }
    void setParams (const Opto3AParams& np) { if (np != p) { p = np; update(); } }
    double gain (double xDb) const
    {
        const double o = xDb - thr;
        if (2 * o < -knee) return 0;
        if (2 * std::abs (o) <= knee) return (1 - 1 / ratio) * (o + knee / 2) * (o + knee / 2) / (2 * knee);
        return (1 - 1 / ratio) * o;
    }
    double scDriveDb() const { return p.peak * 0.4; }
    double curve (double xin) const { return xin - gain (xin + p.peak * 0.4); }

    void process (float* const* chans, int numCh, int n) noexcept
    {
        float* L = chans[0]; float* R = numCh > 1 ? chans[1] : chans[0];
        float pk = 0, grMax = 0;
        for (int i = 0; i < n; ++i)
        {
            const double sl = sc[0].process (L[i] * scG), sr = sc[1].process (R[i] * scG);
            const double t = gain (linToDb (std::max (std::abs (sl), std::abs (sr))));
            const double atk = coef (clampv (1.5 * 6 / (6 + std::max (t - fast, 0.0)) * 2, 0.4, 3.0) * cellAtk, fs);
            const double memTarget = clampv (slowS / 12, 0.0, 1.0);
            mem = memTarget > mem ? memA * mem + (1 - memA) * memTarget : memR * mem + (1 - memR) * memTarget;
            const double relSlow = coef ((170 + 1500 * mem * memScale) * cellSlow, fs);
            fast  = t > fast  ? atk * fast  + (1 - atk) * t : relFast * fast + (1 - relFast) * t;
            slowS = t > slowS ? atk * slowS + (1 - atk) * t : relSlow * slowS + (1 - relSlow) * t;
            const double gr = 0.6 * fast + 0.4 * slowS;
            const double g = dbToLin (-gr) * outG;
            double yl = L[i] * g, yr = R[i] * g;
            if (p.analog)
            {
                yl = sat (yl, ampCeil, ampBias); yr = sat (yr, ampCeil, ampBias);
                yl = col[0].process (outX[0].process (yl)) + noise[0].next();
                yr = col[1].process (outX[1].process (yr)) + noise[1].next();
            }
            yl = dc[0].process (yl); yr = dc[1].process (yr);
            L[i] = (float) yl; if (numCh > 1) R[i] = (float) yr;
            pk = std::max (pk, (float) std::max (std::abs (yl), std::abs (yr)));
            grMax = std::max (grMax, (float) gr);
        }
        outPeak = pk; grMeter = grMax;
    }
    float outPeak = 0, grMeter = 0;

private:
    void update()
    {
        using namespace circuit;
        const auto c = design3aSC (p, fs); for (auto& b : sc) b.c = c;
        scG = dbToLin (p.peak * 0.4);
        outG = dbToLin ((p.gain - 50) * 0.5);
        ratio = p.limit ? 12 : 3; knee = p.limit ? 6 : 14; thr = -12;
        const auto& C = cell3a[clampv (p.cell, 0, 2)]; const auto& A = amp3a[clampv (p.amp, 0, 1)]; const auto& O = out3a[clampv (p.outX, 0, 2)];
        cellAtk = C.atk; cellSlow = C.slow;
        relFast = coef (60 / std::log (6.0) * C.rel, fs);
        memA = coef (1500, fs); memR = coef (6000, fs);
        memScale = p.memory / 50;
        const double age = p.age / 100, iron = p.iron / 100, V = std::pow (p.headroom / 24, 1.5), ceilAge = 1 - 0.25 * age;
        ampCeil = A.ceil * V * ceilAge; ampBias = A.b;
        for (size_t k = 0; k < 2; ++k)
        {
            outX[k].set (&O.x, fs, iron, ceilAge);
            noise[k].set (noiseDb (A.floor, p.noise, age), p.analog && p.noise > 0);
        }
        const auto cc = designAnalog (p, fs); col[0].set (cc); col[1].set (cc);
    }
    Opto3AParams p;
    double fs = 48000, fast = 0, slowS = 0, mem = 0, scG = 1, outG = 1, ratio = 3, knee = 14, thr = -12, relFast = 0, memA = 0, memR = 0;
    double cellAtk = 1, cellSlow = 1, memScale = 1, ampCeil = 1.8, ampBias = 0.05;
    Biquad sc[2]; DCBlock dc[2]; Cascade<8> col[2]; Xfmr outX[2]; Noise noise[2];
};

// ================================================================= Tube Pre / EQ
class Tube610
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (size_t c = 0; c < 2; ++c) { auto& st = ch[c]; st.dc.prepare (fs); st.secs.reset(); st.inX.reset(); st.outX.reset(); st.noise.prepare (fs, 45678u + 911u * (uint32_t) c); }
        update();
    }
    void setParams (const Tube610Params& np) { if (np != p) { p = np; update(); } }
    void process (float* const* chans, int numCh, int n) noexcept
    {
        float pk = 0;
        for (int c = 0; c < numCh && c < 2; ++c)
        {
            auto& st = ch[(size_t) c]; float* buf = chans[c];
            for (int i = 0; i < n; ++i)
            {
                double x = buf[i] * inG;
                if (p.analog) { x = st.inX.process (x); x = sat (x * d1, c1, b1) / d1; }
                x = st.secs.process (x);
                x *= lvG;
                if (p.analog) { x = sat (x, c2, b2); x = st.outX.process (x); x += st.noise.next(); }
                x = st.dc.process (x) * outG;
                buf[i] = (float) x;
                pk = std::max (pk, (float) std::abs (x));
            }
        }
        outPeak = pk;
    }
    float outPeak = 0, grMeter = 0;

private:
    void update()
    {
        using namespace circuit;
        const auto& T = tube610[clampv (p.tube, 0, 2)]; const auto& X = in610[clampv (p.inX, 0, 2)]; const auto& O = out610[clampv (p.outX, 0, 2)];
        const double age = p.age / 100, iron = p.iron / 100, V = std::pow (p.headroom / 24, 1.5), ceilAge = 1 - 0.25 * age;
        const auto ana = designAnalog (p, fs);
        for (size_t c = 0; c < 2; ++c)
        {
            auto& st = ch[c];
            const auto bands = design610 (p, fs, c ? 1 + 0.03 * age : 1.0);
            std::vector<Coefs> all = ana;
            for (int b = 0; b < k610NumBands; ++b)
                if (p.eqIn || b == k610Imp)
                    for (auto& k : bands[(size_t) b].secs) all.push_back (k);
            st.secs.set (all);
            st.inX.set (&X.x, fs, iron, ceilAge); st.outX.set (&O.x, fs, iron, ceilAge);
            st.noise.set (noiseDb (T.floor, p.noise, age), p.analog && p.noise > 0);
        }
        d1 = p.input == 0 ? 1.8 : p.input == 2 ? 1.35 : 1.0;
        c1 = 1.5 * T.ceil * V * ceilAge; c2 = 1.8 * T.ceil * V * ceilAge;
        b1 = T.b + p.bias / 100 * 0.3; b2 = b1 * 0.6;
        inG = dbToLin (spec::gain610[(size_t) clampv (p.gain, 0, 4)]) * (p.phase ? -1.0 : 1.0);
        lvG = dbToLin (spec::levelDb610 (p.level));
        outG = dbToLin (p.output);
    }
    struct Chan { Cascade<12> secs; DCBlock dc; Xfmr inX, outX; Noise noise; };
    std::array<Chan, 2> ch;
    Tube610Params p;
    double fs = 48000, inG = 1, lvG = 1, outG = 1, d1 = 1, c1 = 1.5, c2 = 1.8, b1 = 0.15, b2 = 0.09;
};

// ================================================================= Tube opto compressor (T4-style cell)
class Opto2A
{
public:
    struct Var { double atk, rel, slow; };
    static const Var& var (int i) { static const Var v[3] = { { 1.2, 1.3, 1.6 }, { 1.0, 1.0, 1.0 }, { 0.85, 0.75, 0.6 } }; return v[clampv (i, 0, 2)]; }
    void prepare (double sampleRate)
    {
        fs = sampleRate; fast = slowS = mem = 0;
        for (size_t c = 0; c < 2; ++c) { sc[c].reset(); dc[c].prepare (fs); col[c].reset(); outX[c].reset(); noise[c].prepare (fs, c ? 68411u : 67890u); }
        update();
    }
    void setParams (const Opto2AParams& np) { if (np != p) { p = np; update(); } }
    double gain (double xDb) const
    {
        const double o = xDb - thr;
        if (2 * o < -knee) return 0;
        if (2 * std::abs (o) <= knee) return (1 - 1 / ratio) * (o + knee / 2) * (o + knee / 2) / (2 * knee);
        return (1 - 1 / ratio) * o;
    }
    double curve (double xin) const { return xin - gain (xin + p.peak * 0.3); }
    void process (float* const* chans, int numCh, int n) noexcept
    {
        float* L = chans[0]; float* R = numCh > 1 ? chans[1] : chans[0];
        float pk = 0, grMax = 0;
        for (int i = 0; i < n; ++i)
        {
            const double xl = L[i], xr = R[i];
            const double sl = sc[0].process (xl * scG), sr = sc[1].process (xr * scG);
            const double t = gain (linToDb (std::max (std::abs (sl), std::abs (sr))));
            const double atk = coef (clampv (10 * 6 / (6 + std::max (t - fast, 0.0)), 2.0, 12.0) * atkK, fs);
            const double memTarget = clampv (slowS / 12, 0.0, 1.0);
            mem = memTarget > mem ? memA * mem + (1 - memA) * memTarget : memR * mem + (1 - memR) * memTarget;
            const double relSlow = coef ((400 + 4000 * mem * memScale) * slowK, fs);
            fast  = t > fast  ? atk * fast  + (1 - atk) * t : relFast * fast + (1 - relFast) * t;
            slowS = t > slowS ? atk * slowS + (1 - atk) * t : relSlow * slowS + (1 - relSlow) * t;
            const double gr = 0.6 * fast + 0.4 * slowS;
            const double g = dbToLin (-gr) * outG;
            double yl = xl * g, yr = xr * g;
            if (p.analog)
            {
                yl = sat (yl, ampCeil, ampBias); yr = sat (yr, ampCeil, ampBias);
                yl = col[0].process (outX[0].process (yl)) + noise[0].next();
                yr = col[1].process (outX[1].process (yr)) + noise[1].next();
            }
            yl = dc[0].process (yl) + dryG * xl; yr = dc[1].process (yr) + dryG * xr;
            L[i] = (float) yl; if (numCh > 1) R[i] = (float) yr;
            pk = std::max (pk, (float) std::max (std::abs (yl), std::abs (yr)));
            grMax = std::max (grMax, (float) gr);
        }
        outPeak = pk; grMeter = grMax;
    }
    float outPeak = 0, grMeter = 0;

private:
    void update()
    {
        using namespace circuit;
        const auto& V2 = var (p.variant);
        const auto c = design2aSC (p, fs); for (auto& b : sc) b.c = c;
        scG = dbToLin (p.peak * 0.3);
        outG = dbToLin ((p.gain - 50) * 0.5);
        ratio = p.limit ? 12 : 4; knee = p.limit ? 8 : 14; thr = -10;
        const auto& C = cell2a[clampv (p.cell, 0, 2)]; const auto& T = tube2a[clampv (p.tube, 0, 2)]; const auto& O = out2a[clampv (p.outX, 0, 2)];
        atkK = C.atk * V2.atk;
        relFast = coef (60 / std::log (6.0) * C.rel * V2.rel * (p.rel ? 0.5 : 1.0), fs);
        slowK = C.slow * V2.slow * (p.rel ? 0.35 : 1.0);
        memA = coef (2500, fs); memR = coef (10000, fs);
        memScale = p.memory / 50;
        const double age = p.age / 100, iron = p.iron / 100, V = std::pow (p.headroom / 24, 1.5), ceilAge = 1 - 0.25 * age;
        ampCeil = T.ceil * V * ceilAge; ampBias = T.b + p.bias / 100 * 0.25;
        for (size_t k = 0; k < 2; ++k)
        {
            outX[k].set (&O.x, fs, iron, ceilAge);
            noise[k].set (noiseDb (T.floor, p.noise, age), p.analog && p.noise > 0);
        }
        const auto cc = designAnalog (p, fs); col[0].set (cc); col[1].set (cc);
        dryG = p.dry / 100;
    }
    Opto2AParams p;
    double fs = 48000, fast = 0, slowS = 0, mem = 0, scG = 1, outG = 1, ratio = 4, knee = 14, thr = -10, relFast = 0, memA = 0, memR = 0;
    double atkK = 1, slowK = 1, memScale = 1, ampCeil = 1.5, ampBias = 0.16, dryG = 0;
    Biquad sc[2]; DCBlock dc[2]; Cascade<8> col[2]; Xfmr outX[2]; Noise noise[2];
};

// ================================================================= OTA pedal compressor (feedback)
class OtaComp
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; env = 0;
        for (size_t c = 0; c < 2; ++c) { dc[c].prepare (fs); col[c].reset(); tone[c].reset(); noise[c].prepare (fs, c ? 57391u : 56789u); }
        update();
    }
    void setParams (const OtaParams& np) { if (np != p) { p = np; update(); } }
    // steady state of the feedback loop: y + K²y³ = x → gain reduction (dB) for a level after SENS
    double gain (double xDb) const
    {
        const double x = dbToLin (xDb), K2 = K * K;
        double y = std::min (x, std::cbrt (x / K2));
        for (int i = 0; i < 30; ++i) y -= (K2 * y * y * y + y - x) / (3 * K2 * y * y + 1);
        return xDb - linToDb (y);
    }
    double curve (double xin) const { const double x = xin + p.sens * 0.3; return x - gain (x); }
    void process (float* const* chans, int numCh, int n) noexcept
    {
        float* L = chans[0]; float* R = numCh > 1 ? chans[1] : chans[0];
        float pk = 0, grMax = 0;
        for (int i = 0; i < n; ++i)
        {
            const double xl = L[i], xr = R[i];
            double ul = xl, ur = xr;
            if (p.analog) { ul = sat (ul, otaCeil, otaBias); ur = sat (ur, otaCeil, otaBias); }
            ul *= pre; ur *= pre;
            const double ke = K * env, g = 1 / (1 + ke * ke);
            double yl = ul * g, yr = ur * g;
            const double lv = std::max (std::abs (yl), std::abs (yr));
            env = lv > env ? aA * env + (1 - aA) * lv : aR * env + (1 - aR) * lv;
            if (p.analog)
            {
                yl = sat (yl, bufCeil, 0.02); yr = sat (yr, bufCeil, 0.02);
                yl = col[0].process (yl) + noise[0].next(); yr = col[1].process (yr) + noise[1].next();
            }
            yl = tone[0].process (yl); yr = tone[1].process (yr);
            yl = dc[0].process (yl) * outG + dryG * xl; yr = dc[1].process (yr) * outG + dryG * xr;
            L[i] = (float) yl; if (numCh > 1) R[i] = (float) yr;
            pk = std::max (pk, (float) std::max (std::abs (yl), std::abs (yr)));
            grMax = std::max (grMax, (float) (20 * std::log10 (1 + ke * ke)));
        }
        outPeak = pk; grMeter = grMax;
    }
    float outPeak = 0, grMeter = 0;

private:
    void update()
    {
        using namespace circuit;
        const auto& O = ota[clampv (p.ota, 0, 2)]; const auto& B = otaBuf[clampv (p.buf, 0, 1)];
        const double age = p.age / 100, V = std::pow (p.headroom / 24, 1.5), ceilAge = 1 - 0.25 * age;
        pre = dbToLin (p.sens * 0.3);
        K = 10 * O.k;
        aA = coef ((p.attack ? 1 : 6) * (1 + 0.5 * age), fs); aR = coef (350 * (1 + 0.5 * age), fs);
        otaCeil = O.ceil * V * ceilAge; otaBias = O.b + p.bias / 100 * 0.2;
        bufCeil = B.ceil * V * ceilAge;
        const auto tc = designTone (p, fs); tone[0].c = tc; tone[1].c = tc;
        for (size_t k = 0; k < 2; ++k) noise[k].set (noiseDb (O.floor + p.sens * 0.15, p.noise, age), p.analog && p.noise > 0);
        const auto cc = designAnalog (p, fs); col[0].set (cc); col[1].set (cc);
        dryG = p.dry / 100; outG = dbToLin (p.output);
    }
    OtaParams p;
    double fs = 48000, env = 0, pre = 1, K = 10, aA = 0, aR = 0, otaCeil = 1.6, otaBias = 0.04, bufCeil = 1.4, dryG = 0, outG = 1;
    DCBlock dc[2]; Cascade<6> col[2]; Biquad tone[2]; Noise noise[2];
};

// ================================================================= harmonic analysis (CIRCUIT panel)
// Sine through a fresh copy of the module (noise off); H2..H7 in dB re the fundamental, THD in %.
struct Harmonics { std::array<double, 6> h {}; double thd = 0, gr = 0; };
template <class Module, class Params>
inline Harmonics measureHarmonics (Params p, double fs, double f0, double levelDb)
{
    p.noise = 0;
    Module m; m.prepare (fs); m.setParams (p);
    const int n = (int) std::lround (fs * 0.3), N = (int) std::lround (fs * 0.1);
    const double A = dbToLin (levelDb);
    std::vector<float> L ((size_t) n), R ((size_t) n);
    for (int i = 0; i < n; ++i) L[(size_t) i] = R[(size_t) i] = (float) (A * std::sin (2 * kPi * f0 * i / fs));
    for (int i = 0; i < n; i += 256) { float* ch[2] = { L.data() + i, R.data() + i }; m.process (ch, 2, std::min (256, n - i)); }
    auto mag = [&] (double f)
    {
        double re = 0, im = 0;
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * kPi * i / (N - 1)), x = L[(size_t) (n - N + i)] * w, ph = 2 * kPi * f * i / fs;
            re += x * std::cos (ph); im += x * std::sin (ph);
        }
        return std::hypot (re, im);
    };
    Harmonics out; const double h1 = std::max (mag (f0), 1e-12); double sum = 0;
    for (int k = 2; k <= 7; ++k)
    {
        const double v = f0 * k < fs * 0.45 ? mag (f0 * k) : 0.0;
        sum += v * v; out.h[(size_t) (k - 2)] = 20 * std::log10 (std::max (v / h1, 1e-7));
    }
    out.thd = std::sqrt (sum) / h1 * 100; out.gr = m.grMeter;
    return out;
}

} // namespace vr
