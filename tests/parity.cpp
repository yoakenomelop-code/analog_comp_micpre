// C++ vs JS parity: node tests/parity_gen.js && g++ -O2 -std=c++17 tests/parity.cpp -o /tmp/vr_parity && /tmp/vr_parity
#include "../Source/DSP.h"
#include <cstdio>
#include <vector>
#include <string>
#include "parity_cases.h"
int main()
{
    const int N = 96000, BS = 300; const double FS = 48000;
    FILE* f = std::fopen ("tests/parity_js_out.bin", "rb"); if (! f) return 1;
    std::fseek (f, 0, SEEK_END); const long bytes = std::ftell (f); std::fseek (f, 0, SEEK_SET);
    std::vector<float> js ((size_t) bytes / 4); if (std::fread (js.data(), 4, js.size(), f) != js.size()) return 1; std::fclose (f);
    double worst = -400; int k = 0;
    forCases ([&] (auto m, auto p0, const auto& ev, const char* type)
    {
        std::vector<float> L (N), R (N); uint32_t s = 12345;
        for (int i = 0; i < N; i++)
        {
            s = s * 1103515245u + 12345u; const double nz = ((double) s / 4294967296.0 - 0.5) * 0.05;
            const double t = (i % 19000) / FS, env = std::exp (-t * 3) * std::min (1.0, t * 300) * (i < N / 2 ? 0.7 : 0.25);
            L[(size_t) i] = (float) (env * (0.6 * std::sin (2 * vr::kPi * 110 * i / FS) + 0.25 * std::sin (2 * vr::kPi * 1830 * i / FS) + nz));
            R[(size_t) i] = (float) (env * (0.5 * std::sin (2 * vr::kPi * 165 * i / FS) + nz * 0.7));
        }
        m.prepare (FS); m.setParams (p0);
        size_t evi = 0;
        for (int i = 0, blk = 0; i < N; i += BS, ++blk)
        {
            while (evi < ev.size() && ev[evi].first == blk) { m.setParams (ev[evi].second); ++evi; }
            float* ch[2] = { L.data() + i, R.data() + i };
            m.process (ch, 2, std::min (BS, N - i));
        }
        double md = 0, mx = 0; int first = -1;
        for (int i = 0; i < N; i++)
        {
            const double d = std::max (std::abs (L[(size_t) i] - js[(size_t) (2 * k) * N + (size_t) i]), std::abs (R[(size_t) i] - js[(size_t) (2 * k + 1) * N + (size_t) i]));
            if (d > 1e-5 && first < 0) first = i;
            md = std::max (md, d); mx = std::max (mx, (double) std::abs (js[(size_t) (2 * k) * N + (size_t) i]));
        }
        const double d = 20 * std::log10 (md / std::max (mx, 1e-9) + 1e-20); worst = std::max (worst, d);
        std::printf ("case %2d %-8s diff %7.1f dB re peak %.3f%s\n", k, type, d, mx, first >= 0 ? (" first diverge " + std::to_string (first)).c_str() : "");
        ++k;
    });
    std::printf ("cases %d worst diff %.1f dB re peak\n", k, worst);
    return worst > -100 ? 2 : 0;
}
