// Автотест DSP-ядра: g++ -O2 -std=c++17 -I../Source engine_test.cpp -o engine_test
#include "ChoirEngine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace choir;

static std::vector<float> makeVoice (double sr, double seconds, double f0 = 150.0)
{
    // пилообразная волна + простые форманты (резонансные фильтры) + вибрато
    const int n = (int) (sr * seconds);
    std::vector<float> x ((size_t) n);
    double ph = 0.0, y1a = 0, y2a = 0, y1b = 0, y2b = 0;
    auto reson = [&] (double in, double fc, double bw, double& y1, double& y2) {
        const double r = std::exp (-3.14159265 * bw / sr);
        const double a1 = -2.0 * r * std::cos (2 * 3.14159265 * fc / sr), a2 = r * r;
        const double y = (1 - r) * in - a1 * y1 - a2 * y2;
        y2 = y1;
        y1 = y;
        return y;
    };
    for (int i = 0; i < n; ++i)
    {
        const double vib = 1.0 + 0.008 * std::sin (2 * 3.14159265 * 5.2 * i / sr);
        ph += f0 * vib / sr;
        ph -= std::floor (ph);
        const double saw = 2.0 * ph - 1.0;
        const double env = std::min (1.0, i / (0.05 * sr));
        x[(size_t) i] = (float) (env * 0.5 * (reson (saw, 700, 110, y1a, y2a) + 0.7 * reson (saw, 1220, 140, y1b, y2b)) * 6.0);
    }
    double e = 0;
    for (float v : x) e += (double) v * v;
    const float g = (float) (0.1 / std::sqrt (e / n));
    for (auto& v : x) v *= g;
    return x;
}

static std::vector<float> makeNoise (int n)
{
    Rng r (3);
    std::vector<float> x ((size_t) n);
    for (auto& v : x) v = (r.next01() * 2.0f - 1.0f) * 0.17f;
    return x;
}

// высота тона по автокорреляции, Гц
static double estimateF0 (const std::vector<float>& x, double sr)
{
    const int a = (int) (sr * 1.0), len = (int) (sr * 0.5);
    double best = 0; int bestLag = 0;
    for (int lag = (int) (sr / 700); lag < (int) (sr / 60); ++lag)
    {
        double c = 0, e1 = 0, e2 = 0;
        for (int i = 0; i < len; ++i) { c += x[(size_t) (a + i)] * x[(size_t) (a + i + lag)]; e1 += x[(size_t) (a + i)] * x[(size_t) (a + i)]; e2 += x[(size_t) (a + i + lag)] * x[(size_t) (a + i + lag)]; }
        const double nc = c / std::sqrt (e1 * e2 + 1e-12);
        if (nc > best) { best = nc; bestLag = lag; }
    }
    return bestLag ? sr / bestLag : 0;
}

struct Result { double rmsL, rmsR, rmsIn, peak; bool bad; double hfRatio; };

static Result run (const Params& p, const std::vector<float>& in, double sr, double& cpuSec)
{
    ChoirEngine e;
    e.prepare (sr);
    e.setParams (p);
    const int n = (int) in.size();
    std::vector<float> L ((size_t) n), R ((size_t) n);
    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < n; pos += 480)
    {
        const int m = std::min (480, n - pos);
        e.process (in.data() + pos, L.data() + pos, R.data() + pos, m);
    }
    cpuSec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

    Result r {};
    const int a = (int) (0.5 * sr); // пропускаем разгон
    double sl = 0, sr_ = 0, si = 0, hf = 0, tot = 0;
    float prevL = 0;
    for (int i = a; i < n; ++i)
    {
        if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) r.bad = true;
        sl += L[(size_t) i] * L[(size_t) i];
        sr_ += R[(size_t) i] * R[(size_t) i];
        si += in[(size_t) i] * in[(size_t) i];
        r.peak = std::max<double> (r.peak, std::max (std::abs (L[(size_t) i]), std::abs (R[(size_t) i])));
        const double d = L[(size_t) i] - prevL; // грубая оценка "яркости"
        prevL = L[(size_t) i];
        hf += d * d;
        tot += L[(size_t) i] * L[(size_t) i];
    }
    const double cnt = n - a;
    r.rmsL = std::sqrt (sl / cnt);
    r.rmsR = std::sqrt (sr_ / cnt);
    r.rmsIn = std::sqrt (si / cnt);
    r.hfRatio = tot > 0 ? std::sqrt (hf / tot) : 0;
    return r;
}

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++fails; std::printf ("  FAIL: %s\n", msg); } else std::printf ("  ok:   %s\n", msg); } while (0)

int main()
{
    const double sr = 48000.0;
    const auto voice = makeVoice (sr, 4.0);
    double cpu = 0;

    Params base;
    base.group[0] = { -0.6f, 0.5f, 1.0f };
    base.group[1] = { -0.2f, 0.5f, 1.0f };
    base.group[2] = { 0.2f, 0.5f, 1.0f };
    base.group[3] = { 0.6f, 0.5f, 1.0f };

    std::printf ("[1] базовый режим\n");
    auto r = run (base, voice, sr, cpu);
    std::printf ("  in rms %.3f  out L %.3f R %.3f  peak %.3f  cpu %.1f%% of realtime\n", r.rmsIn, r.rmsL, r.rmsR, r.peak, 100.0 * cpu / 4.0);
    CHECK (! r.bad, "нет NaN/Inf");
    CHECK (r.peak < 1.0, "пик < 1.0 при входе rms 0.1");
    const double lvl = 20 * std::log10 ((r.rmsL + r.rmsR) * 0.5 / r.rmsIn);
    std::printf ("  уровень относительно входа: %+.1f dB\n", lvl);
    CHECK (lvl > -9 && lvl < 6, "уровень хора сопоставим со входом (-9..+6 dB)");

    std::printf ("[2] панорама: все группы слева / справа\n");
    Params pl = base, pr = base;
    for (auto& g : pl.group) g.x = -1.0f;
    for (auto& g : pr.group) g.x = 1.0f;
    auto a = run (pl, voice, sr, cpu);
    auto b = run (pr, voice, sr, cpu);
    std::printf ("  слева: L %.3f R %.3f | справа: L %.3f R %.3f\n", a.rmsL, a.rmsR, b.rmsL, b.rmsR);
    CHECK (a.rmsL > 3 * a.rmsR, "группы слева звучат в основном в левом канале");
    CHECK (b.rmsR > 3 * b.rmsL, "группы справа звучат в основном в правом канале");

    std::printf ("[3] дальность: y=0 (рядом) против y=1 (в глубине), реверберация выключена\n");
    Params near = base, far = base;
    near.reverbMix = far.reverbMix = 0.0f;
    for (auto& g : near.group) g.y = 0.0f;
    for (auto& g : far.group) g.y = 1.0f;
    const auto noise = makeNoise ((int) (sr * 3));
    auto n1 = run (near, noise, sr, cpu);
    auto f1 = run (far, noise, sr, cpu);
    std::printf ("  рядом rms %.3f hf %.3f | далеко rms %.3f hf %.3f\n", (n1.rmsL + n1.rmsR) / 2, n1.hfRatio, (f1.rmsL + f1.rmsR) / 2, f1.hfRatio);
    CHECK ((f1.rmsL + f1.rmsR) < 0.75 * (n1.rmsL + n1.rmsR), "далёкий хор тише");
    CHECK (f1.hfRatio < 0.75 * n1.hfRatio, "далёкий хор темнее (на шуме: меньше верхов)");

    std::printf ("[4] реверберация: хвост после остановки входа\n");
    Params rv = base;
    rv.reverbMix = 0.6f;
    rv.reverbSize = 1.0f;
    {
        auto in2 = voice;
        for (size_t i = in2.size() / 2; i < in2.size(); ++i) in2[i] = 0.0f; // тишина во второй половине
        ChoirEngine e;
        e.prepare (sr);
        e.setParams (rv);
        std::vector<float> L (in2.size()), R (in2.size());
        e.process (in2.data(), L.data(), R.data(), (int) in2.size());
        double tail = 0;
        for (size_t i = in2.size() / 2 + (size_t) (0.5 * sr); i < in2.size() / 2 + (size_t) (0.7 * sr); ++i) tail += L[i] * L[i];
        tail = std::sqrt (tail / (0.2 * sr));
        std::printf ("  rms хвоста через 0.5 с после остановки: %.4f\n", tail);
        CHECK (tail > 0.003 && tail < 0.1, "есть хвост реверберации, не громче входа");
    }

    std::printf ("[5] режимы гармонизации: измеряем высоту каждой группы по отдельности (вход 150 Гц)\n");
    static const float semis[5][4] = { { 0, 0, 0, 0 }, { 12, 0, 0, -12 }, { 12, 7, 0, -12 }, { 12, 7, 4, -12 }, { 12, 7, 3, -12 } };
    for (int m = 0; m < 5; ++m)
        for (int g = 0; g < 4; ++g)
        {
            Params p = base;
            p.harmony = m; p.reverbMix = 0.0f; p.voices = 1; p.spread = 0.0f; p.vibrato = 0.0f;
            for (int k = 0; k < 4; ++k) p.group[(size_t) k].level = k == g ? 1.0f : 0.0f;
            ChoirEngine e; e.prepare (sr); e.setParams (p);
            std::vector<float> L (voice.size()), R (voice.size()), M (voice.size());
            e.process (voice.data(), L.data(), R.data(), (int) voice.size());
            for (size_t i = 0; i < M.size(); ++i) M[i] = L[i] + R[i];
            const double f = estimateF0 (M, sr);
            const double expect = 150.0 * std::pow (2.0, semis[m][g] / 12.0);
            char msg[120];
            std::snprintf (msg, sizeof msg, "режим %d группа %d: %.1f Гц (ожидалось %.1f)", m, g, f, expect);
            CHECK (std::abs (f / expect - 1.0) < 0.04, msg);
        }

    std::printf ("[6] нагрузка: 8 голосов x 4 группы + гармонии\n");
    Params heavy = base;
    heavy.voices = 8;
    heavy.harmony = 3;
    auto h = run (heavy, voice, sr, cpu);
    std::printf ("  CPU: %.1f%% одного ядра при 48 кГц\n", 100.0 * cpu / 4.0);
    CHECK (100.0 * cpu / 4.0 < 40.0, "нагрузка < 40% одного ядра (сборка без оптимизации хуже)");
    (void) h;

    std::printf ("\n%s (%d провалов)\n", fails ? "ТЕСТЫ НЕ ПРОЙДЕНЫ" : "ВСЕ ТЕСТЫ ПРОЙДЕНЫ", fails);
    return fails ? 1 : 0;
}
