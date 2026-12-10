// ChoirEngine.h - "один голос -> хор" DSP, без зависимостей от JUCE.
//
// Схема:
//   моно-вход -> общий буфер задержки
//   4 группы (Sopranos, Altos, Tenors, Basses) x до 8 голосов
//     каждый голос = своя задержка (разброс по времени) + дрейф + вибрато
//                    (+ питч-шифтер, если выбрана гармонизация)
//     голоса группы раскладываются по панораме вокруг центра группы
//   положение группы на сцене (x: лево-право, y: ближе-дальше) управляет:
//     панорамой, громкостью, "воздухом" (фильтр), предзадержкой и долей реверберации
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace choir
{
constexpr int kGroups = 4;
constexpr int kMaxVoices = 8;
constexpr float kPi = 3.14159265358979f;

struct Params
{
    struct Group
    {
        float x = 0.0f;      // -1 (лево) .. +1 (право)
        float y = 0.5f;      // 0 (рядом со слушателем) .. 1 (в глубине зала)
        float level = 1.0f;  // линейный множитель
    };

    std::array<Group, kGroups> group;
    int voices = 6;           // голосов в каждой группе, 1..8
    float spread = 0.5f;      // разброс по времени и "живой" дрейф высоты, 0..1
    float vibrato = 0.4f;     // 0..1
    int harmony = 0;          // 0 унисон, 1 октавы, 2 квинты, 3 мажор, 4 минор
    float reverbMix = 0.35f;  // 0..1
    float reverbSize = 0.75f; // 0..1
};

// ---------------------------------------------------------------------------
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 1) : s (seed * 2654435761u + 12345u) {}
    float next01()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (float) (s & 0xFFFFFFu) / 16777216.0f;
    }
};

// Кольцевой буфер с кубической (Hermite) интерполяцией.
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0;
    int w = 0;

    void init (int sizePow2)
    {
        buf.assign ((size_t) sizePow2, 0.0f);
        mask = sizePow2 - 1;
        w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x)
    {
        buf[(size_t) w] = x;
        w = (w + 1) & mask;
    }
    // d - задержка в отсчётах (>= 3), d=1 -> последний записанный отсчёт
    inline float read (float d) const
    {
        const float pos = (float) w - d;
        const float fl = std::floor (pos);
        const float f = pos - fl;
        const int i = (int) fl;
        const float ym1 = buf[(size_t) ((i - 1) & mask)];
        const float y0 = buf[(size_t) (i & mask)];
        const float y1 = buf[(size_t) ((i + 1) & mask)];
        const float y2 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
};

// Реверберация в стиле Freeverb, стерео-вход (сохраняем картину сцены).
class Reverb
{
public:
    void prepare (double sr)
    {
        const float sc = (float) (sr / 44100.0);
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4] = { 556, 441, 341, 225 };
        const int spread = (int) (23 * sc);
        for (int c = 0; c < 8; ++c)
        {
            combL[c].b.assign ((size_t) (combT[c] * sc), 0.0f);
            combR[c].b.assign ((size_t) (combT[c] * sc) + (size_t) spread, 0.0f);
            combL[c].i = combR[c].i = 0;
            combL[c].store = combR[c].store = 0.0f;
        }
        for (int a = 0; a < 4; ++a)
        {
            apL[a].b.assign ((size_t) (apT[a] * sc), 0.0f);
            apR[a].b.assign ((size_t) (apT[a] * sc) + (size_t) spread, 0.0f);
            apL[a].i = apR[a].i = 0;
        }
        hpL = hpR = 0.0f;
        hpCoef = 1.0f - std::exp (-2.0f * kPi * 160.0f / (float) sr);
    }

    void setSize (float size01)
    {
        fb = 0.70f + 0.28f * std::clamp (size01, 0.0f, 1.0f);
        damp = 0.45f - 0.25f * std::clamp (size01, 0.0f, 1.0f); // длинный зал - светлее
    }

    inline void process (float inL, float inR, float& outL, float& outR)
    {
        // убираем низ из входа реверберации, чтобы не было "бубнежа"
        hpL += hpCoef * (inL - hpL);
        hpR += hpCoef * (inR - hpR);
        const float l = (inL - hpL) * 0.015f;
        const float r = (inR - hpR) * 0.015f;
        float oL = 0.0f, oR = 0.0f;
        for (int c = 0; c < 8; ++c)
        {
            oL += combL[c].process (l, fb, damp);
            oR += combR[c].process (r, fb, damp);
        }
        for (int a = 0; a < 4; ++a)
        {
            oL = apL[a].process (oL);
            oR = apR[a].process (oR);
        }
        outL = oL * 3.0f;
        outR = oR * 3.0f;
    }

private:
    struct Comb
    {
        std::vector<float> b;
        int i = 0;
        float store = 0.0f;
        inline float process (float in, float feedback, float d)
        {
            const float out = b[(size_t) i];
            store = out * (1.0f - d) + store * d;
            b[(size_t) i] = in + store * feedback;
            if (++i >= (int) b.size()) i = 0;
            return out;
        }
    };
    struct AllPass
    {
        std::vector<float> b;
        int i = 0;
        inline float process (float in)
        {
            const float bo = b[(size_t) i];
            const float out = -in + bo;
            b[(size_t) i] = in + bo * 0.5f;
            if (++i >= (int) b.size()) i = 0;
            return out;
        }
    };
    std::array<Comb, 8> combL, combR;
    std::array<AllPass, 4> apL, apR;
    float fb = 0.85f, damp = 0.3f;
    float hpL = 0.0f, hpR = 0.0f, hpCoef = 0.01f;
};

// ---------------------------------------------------------------------------
class ChoirEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        delay.init (1 << 16);
        reverb.prepare (sampleRate);
        windowSamples = 0.05f * sr;

        static const float baseCut[kGroups] = { 9500.0f, 7500.0f, 6000.0f, 4500.0f };
        Rng rng (7);
        for (int g = 0; g < kGroups; ++g)
        {
            auto& G = groups[(size_t) g];
            G.baseCut = baseCut[g];
            G.pdL.init (1 << 13);
            G.pdR.init (1 << 13);
            for (int k = 0; k < kMaxVoices; ++k)
            {
                Voice& v = voices[(size_t) (g * kMaxVoices + k)];
                v = Voice();
                v.panOff = std::fmod ((float) k * 0.6180339f + 0.31f * (float) g, 1.0f) * 2.0f - 1.0f;
                v.rndTime = rng.next01();
                v.jitter = 0.85f + 0.3f * rng.next01();
                v.driftPhase = rng.next01();
                v.driftInc = (0.25f + 0.65f * rng.next01()) / sr;
                v.driftScale = 0.6f + 0.4f * rng.next01();
                v.vibPhase = rng.next01();
                v.vibInc = (4.6f + 1.8f * rng.next01()) / sr;
                v.vibScale = 0.6f + 0.4f * rng.next01();
                v.phase = rng.next01();
            }
        }
        reset();
        snap = true;
    }

    void reset()
    {
        delay.clear();
        for (auto& G : groups)
        {
            G.pdL.clear();
            G.pdR.clear();
            G.lpL = G.lpR = 0.0f;
        }
        for (auto& v : voices) v.gain = 0.0f;
        ctr = 0;
        snap = true;
    }

    void setParams (const Params& p) { target = p; }

    // in - моно-вход; outL/outR - только "хоровая" часть (без сухого сигнала)
    void process (const float* in, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (ctr == 0)
            {
                controlTick();
                ctr = kCtl;
            }
            --ctr;

            delay.push (in[i]);

            float dirL = 0.0f, dirR = 0.0f, sendL = 0.0f, sendR = 0.0f;

            for (int g = 0; g < kGroups; ++g)
            {
                Group& G = groups[(size_t) g];
                float accL = 0.0f, accR = 0.0f;

                for (int k = 0; k < kMaxVoices; ++k)
                {
                    Voice& v = voices[(size_t) (g * kMaxVoices + k)];
                    if (v.gain < 1.0e-5f && k >= cur.voices) continue;

                    v.driftPhase += v.driftInc;
                    if (v.driftPhase >= 1.0f) v.driftPhase -= 1.0f;
                    v.vibPhase += v.vibInc;
                    if (v.vibPhase >= 1.0f) v.vibPhase -= 1.0f;

                    const float d = v.baseDelay
                                    + v.driftAmp * std::sin (2.0f * kPi * v.driftPhase)
                                    + v.vibAmp * std::sin (2.0f * kPi * v.vibPhase);
                    float y;
                    if (v.ratio == 1.0f)
                    {
                        y = delay.read (std::max (3.0f, d));
                    }
                    else
                    {
                        v.phase += (1.0f - v.ratio) / windowSamples;
                        v.phase -= std::floor (v.phase);
                        float p2 = v.phase + 0.5f;
                        if (p2 >= 1.0f) p2 -= 1.0f;
                        const float w1 = 0.5f - 0.5f * std::cos (2.0f * kPi * v.phase);
                        y = w1 * delay.read (d + v.phase * windowSamples + 3.0f)
                            + (1.0f - w1) * delay.read (d + p2 * windowSamples + 3.0f);
                    }
                    accL += y * v.gL;
                    accR += y * v.gR;
                }

                G.lpL += G.lpCoef * (accL - G.lpL);
                G.lpR += G.lpCoef * (accR - G.lpR);

                // предзадержка (чем дальше группа, тем позже приходит прямой звук)
                G.pdS += (G.pdTarget - G.pdS) * 0.0004f;
                G.pdL.push (G.lpL);
                G.pdR.push (G.lpR);
                const float pl = G.pdL.read (std::max (3.0f, G.pdS));
                const float pr = G.pdR.read (std::max (3.0f, G.pdS));

                dirL += pl * G.distGain;
                dirR += pr * G.distGain;
                sendL += pl * G.send;
                sendR += pr * G.send;
            }

            float rl, rr;
            reverb.process (sendL, sendR, rl, rr);
            const float wet = cur.reverbMix * 1.6f;
            outL[i] = dirL + rl * wet;
            outR[i] = dirR + rr * wet;
        }
    }

private:
    static constexpr int kCtl = 16;

    struct Voice
    {
        float panOff = 0.0f, rndTime = 0.0f, jitter = 1.0f;
        float driftPhase = 0.0f, driftInc = 0.0f, driftScale = 1.0f, driftAmp = 0.0f;
        float vibPhase = 0.0f, vibInc = 0.0f, vibScale = 1.0f, vibAmp = 0.0f;
        float baseDelay = 300.0f;
        float ratio = 1.0f;
        float phase = 0.0f;
        float gain = 0.0f;
        float gL = 0.0f, gR = 0.0f;
    };

    struct Group
    {
        float x = 0.0f, y = 0.5f, level = 1.0f; // сглаженные
        float baseCut = 8000.0f;
        float distGain = 1.0f, send = 0.0f, lpCoef = 1.0f;
        float pdTarget = 3.0f, pdS = 3.0f;
        float voiceNorm = 1.0f;
        float lpL = 0.0f, lpR = 0.0f;
        DelayLine pdL, pdR;
    };

    void controlTick()
    {
        const float dt = (float) kCtl / sr;
        const float cPos = snap ? 1.0f : 1.0f - std::exp (-dt / 0.05f);
        const float cVoice = snap ? 1.0f : 1.0f - std::exp (-dt / 0.12f);

        static const float semis[5][kGroups] = {
            { 0, 0, 0, 0 },
            { 12, 0, 0, -12 },
            { 12, 7, 0, -12 },
            { 12, 7, 4, -12 },
            { 12, 7, 3, -12 },
        };
        const int hm = std::clamp (target.harmony, 0, 4);

        cur.voices = std::clamp (target.voices, 1, kMaxVoices);
        cur.harmony = hm;
        cur.spread += (target.spread - cur.spread) * cPos;
        cur.vibrato += (target.vibrato - cur.vibrato) * cPos;
        cur.reverbMix += (target.reverbMix - cur.reverbMix) * cPos;
        if (std::abs (target.reverbSize - cur.reverbSize) > 1.0e-4f || snap)
        {
            cur.reverbSize += (target.reverbSize - cur.reverbSize) * cPos;
            reverb.setSize (cur.reverbSize);
        }

        for (int g = 0; g < kGroups; ++g)
        {
            Group& G = groups[(size_t) g];
            const auto& T = target.group[(size_t) g];
            G.x += (std::clamp (T.x, -1.0f, 1.0f) - G.x) * cPos;
            G.y += (std::clamp (T.y, 0.0f, 1.0f) - G.y) * cPos;
            G.level += (T.level - G.level) * cPos;

            const float y = G.y;
            G.distGain = std::pow (10.0f, -9.0f * y / 20.0f);
            const float cut = std::min (G.baseCut * std::pow (0.35f, y), 0.45f * sr);
            G.lpCoef = 1.0f - std::exp (-2.0f * kPi * cut / sr);
            G.send = 0.10f + 0.90f * y;
            G.pdTarget = 3.0f + y * 0.030f * sr;

            float sumGain = 0.0f;
            const float ratio = std::pow (2.0f, semis[hm][g] / 12.0f);
            for (int k = 0; k < kMaxVoices; ++k)
            {
                Voice& v = voices[(size_t) (g * kMaxVoices + k)];
                const float tgt = k < cur.voices ? 1.0f : 0.0f;
                v.gain += (tgt - v.gain) * cVoice;
                if (tgt == 0.0f && v.gain < 1.0e-4f) v.gain = 0.0f;
                sumGain += v.gain;

                v.ratio = ratio;
                v.baseDelay = 0.006f * sr + v.rndTime * cur.spread * 0.035f * sr;
                v.driftAmp = v.driftScale * cur.spread * 0.003f * sr;
                v.vibAmp = v.vibScale * cur.vibrato * 0.00045f * sr;
            }
            G.voiceNorm = 1.0f / std::sqrt (std::max (1.0f, sumGain));

            for (int k = 0; k < kMaxVoices; ++k)
            {
                Voice& v = voices[(size_t) (g * kMaxVoices + k)];
                const float pan = std::clamp (G.x + v.panOff * 0.22f, -1.0f, 1.0f);
                const float ang = (pan + 1.0f) * 0.25f * kPi;
                const float a = v.gain * v.jitter * G.voiceNorm * G.level * kMaster;
                v.gL = std::cos (ang) * a;
                v.gR = std::sin (ang) * a;
            }
        }
        if (snap)
        {
            for (auto& G : groups) G.pdS = G.pdTarget;
            snap = false;
        }
    }

    static constexpr float kMaster = 0.7f;

    float sr = 44100.0f;
    float windowSamples = 2205.0f;
    int ctr = 0;
    bool snap = true;
    Params target, cur;
    DelayLine delay;
    Reverb reverb;
    std::array<Group, kGroups> groups;
    std::array<Voice, kGroups * kMaxVoices> voices;
};
} // namespace choir
