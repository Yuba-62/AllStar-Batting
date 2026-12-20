#pragma once

#include <Windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <fstream>
#include <iterator>
#include <string_view>
#pragma comment(lib, "winmm.lib")

// 自作PCM。初回接触時に生成せず、Scene初期化で準備する。
// 非同期再生が終わるまで静的バッファを保持する。
namespace PitchScenes::PlayAudio
{
    inline std::vector<unsigned char> MakeContact(float quality)
    {
        constexpr int rate = 44100;
        constexpr int samples = rate / 3;
        std::vector<unsigned char> wav(44 + samples * 2, 0);
        auto word = [&](int at, uint32_t value, int bytes) {
            for (int i = 0; i < bytes; ++i) wav[at + i] = static_cast<unsigned char>(value >> (i * 8));
        };
        const char* riff = "RIFF"; const char* wave = "WAVEfmt "; const char* data = "data";
        for (int i = 0; i < 4; ++i) { wav[i] = riff[i]; wav[36 + i] = data[i]; }
        for (int i = 0; i < 8; ++i) wav[8 + i] = wave[i];
        word(4, static_cast<uint32_t>(wav.size() - 8), 4);
        word(16, 16, 4); word(20, 1, 2); word(22, 1, 2);
        word(24, rate, 4); word(28, rate * 2, 4); word(32, 2, 2); word(34, 16, 2);
        word(40, samples * 2, 4);
        uint32_t noise = 0x5314u;
        for (int i = 0; i < samples; ++i)
        {
            const float t = static_cast<float>(i) / rate;
            noise = noise * 1664525u + 1013904223u;
            const float n = static_cast<float>(noise >> 8) / 8388607.5f - 1.0f;
            const float attack = (std::min)(t / 0.0007f, 1.0f);
            const float crack = n * std::exp(-t * 190.0f) * (0.38f + quality * 0.18f);
            const bool sweetSpot = quality >= 0.85f;
            const float bodyHz = sweetSpot ? 1450.0f : 510.0f + quality * 290.0f;
            const float body = std::sin(6.2831853f * bodyHz * t) * std::exp(-t * 48.0f) * 0.23f;
            // 芯では高い金属音と倍音を残し、通常の接触音と明確に区別する。
            const float ring = sweetSpot
                ? (std::sin(6.2831853f * 3200.0f * t) * 0.22f +
                   std::sin(6.2831853f * 4800.0f * t) * 0.07f) * std::exp(-t * 20.0f)
                : std::sin(6.2831853f * 2180.0f * t) * std::exp(-t * 26.0f) * quality * 0.10f;
            const int16_t pcm = static_cast<int16_t>(std::clamp((crack + body + ring) * attack, -0.9f, 0.9f) * 32767);
            word(44 + i * 2, static_cast<uint16_t>(pcm), 2);
        }
        return wav;
    }
    inline std::vector<unsigned char> MakeCue(bool reward)
    {
        auto wav = MakeContact(0);
        uint32_t noise = 3451;
        const size_t samples = (wav.size() - 44) / 2;
        for (size_t i = 0; i < samples; ++i)
        {
            const float t = static_cast<float>(i) / 44100.0f;
            noise = noise * 1664525u + 1013904223u;
            const float n = static_cast<float>(noise >> 8) / 8388607.5f - 1;
            const float envelope = std::sin(3.14159265f * static_cast<float>(i) / static_cast<float>(samples));
            const float note = t < 0.11f ? 523.25f : t < 0.22f ? 659.25f : 783.99f;
            const float signal = reward
                ? std::sin(6.2831853f * note * t) * 0.16f * envelope
                : n * 0.10f * envelope * std::exp(-t * 14.0f);
            const uint16_t pcm = static_cast<uint16_t>(static_cast<int16_t>(signal * 32767));
            wav[44 + i * 2] = static_cast<unsigned char>(pcm);
            wav[45 + i * 2] = static_cast<unsigned char>(pcm >> 8);
        }
        return wav;
    }
    inline std::vector<unsigned char> MakeHomeRun()
    {
        auto wav = MakeContact(1.0f);
        constexpr int samples = 79380; // 1.8秒：打撃音から和音へ接続
        wav.resize(44 + samples * 2);
        auto word = [&](int at, uint32_t value) {
            for (int i = 0; i < 4; ++i) wav[at + i] = static_cast<unsigned char>(value >> (8 * i));
        };
        word(4, static_cast<uint32_t>(wav.size() - 8)); word(40, samples * 2);
        uint32_t seed = 7523;
        for (int i = 0; i < samples; ++i)
        {
            const float t = static_cast<float>(i) / 44100;
            seed = seed * 1664525u + 1013904223u;
            const float noise = static_cast<float>(seed >> 8) / 8388607.5f - 1;
            float v = noise * 0.46f * std::exp(-t * 170) +
                std::sin(6.2831853f * 980 * t) * 0.30f * std::exp(-t * 28) +
                std::sin(6.2831853f * 2940 * t) * 0.18f * std::exp(-t * 18);
            const float notes[] = {523.25f, 659.25f, 783.99f, 1046.5f};
            for (int n = 0; n < 4; ++n)
            {
                const float age = t - 0.10f - n * 0.10f;
                if (age > 0)
                    v += std::sin(6.2831853f * notes[n] * age) * 0.075f *
                        (1 - std::exp(-age * 80)) * std::exp(-age * 2.8f);
            }
            v *= (std::min)(t / 0.0007f, 1.0f) * (std::min)((1.8f - t) / 0.12f, 1.0f);
            const uint16_t pcm = static_cast<uint16_t>(static_cast<int16_t>(std::clamp(v, -0.9f, 0.9f) * 32767));
            wav[44 + 2 * i] = static_cast<unsigned char>(pcm); wav[45 + 2 * i] = static_cast<unsigned char>(pcm >> 8);
        }
        return wav;
    }
    // ミットの低い衝撃音に、短い革の擦れを重ねる。打球の金属的な余韻は付けない。
    inline std::vector<unsigned char> MakeCatch()
    {
        auto wav = MakeContact(0);
        uint32_t seed = 9127;
        float filteredNoise = 0;
        const size_t samples = (wav.size() - 44) / 2;
        for (size_t i = 0; i < samples; ++i)
        {
            const float t = static_cast<float>(i) / 44100;
            seed = seed * 1664525u + 1013904223u;
            const float noise = static_cast<float>(seed >> 8) / 8388607.5f - 1;
            filteredNoise += .22f * (noise - filteredNoise);
            const float body = .48f * std::sin(6.2831853f * 165 * t) * std::exp(-t * 48);
            const float leather = .65f * filteredNoise * std::exp(-t * 85);
            const float v = (body + leather) * (std::min)(t / .0008f, 1.0f);
            const uint16_t pcm = static_cast<uint16_t>(static_cast<int16_t>(std::clamp(v, -.9f, .9f) * 32767));
            wav[44 + i * 2] = static_cast<unsigned char>(pcm);
            wav[45 + i * 2] = static_cast<unsigned char>(pcm >> 8);
        }
        return wav;
    }
    enum class Verdict { Out, Single, Double, Triple, HomeRun, Foul };
    inline std::vector<unsigned char> MakeVerdict(Verdict verdict)
    {
        const int rank = static_cast<int>(verdict);
        const bool win = rank >= 1 && rank <= 4;
        const bool hr = verdict == Verdict::HomeRun;
        const float duration = hr ? 2.1f : win ? .55f + rank * .18f : .48f;
        const int count = static_cast<int>(44100 * duration);
        auto wav = MakeContact(0);
        wav.resize(44 + count * 2);
        auto word = [&](int at, uint32_t value) {
            for (int j = 0; j < 4; ++j) wav[at+j] = static_cast<unsigned char>(value >> (8*j));
        };
        word(4, static_cast<uint32_t>(wav.size()-8)); word(40, count*2);
        uint32_t seed = 7391;
        const float notes[] = {659.25f, 987.77f, 1318.51f, 1975.53f};
        for (int i = 0; i < count; ++i)
        {
            const float t = i / 44100.0f;
            seed = seed * 1664525u + 1013904223u;
            const float noise = static_cast<float>(seed >> 8) / 8388607.5f - 1;
            // 短い低音インパクトと電子的なアタック。結果が大きいほど上昇音を重ねる。
            float v = .32f * std::sin(6.2831853f * (90*t + 1.2f*(1-std::exp(-t*35)))) * std::exp(-t*18);
            v += noise * .16f * std::exp(-t*90);
            if (win)
            {
                for (int n = 0; n < (hr ? 4 : rank); ++n)
                {
                    const float age = t - .045f - n * .085f;
                    if (age < 0) continue;
                    v += (.15f * std::sin(6.2831853f * notes[n]*age) +
                          .035f * std::sin(6.2831853f * notes[n]*2*age)) *
                          (1-std::exp(-age*220)) * std::exp(-age*(hr ? 3.2f : 7.0f));
                }
                if (hr && t > .34f)
                {
                    const float age = t-.34f;
                    for (float hz : {329.63f, 493.88f, 659.25f})
                        v += .085f * std::sin(6.2831853f*hz*age) * (1-std::exp(-age*45)) * std::exp(-age*2.7f);
                }
            }
            else
            {
                const float hz = verdict == Verdict::Foul ? 820.0f : 310.0f;
                v += .22f * std::sin(6.2831853f*(hz*t - hz*.65f*t*t)) * std::exp(-t*11);
            }
            v *= (std::min)(t/.001f, 1.0f) * std::clamp((duration-t)/.06f, 0.0f, 1.0f);
            const uint16_t pcm = static_cast<uint16_t>(static_cast<int16_t>(std::tanh(v)*29000));
            wav[44+i*2] = static_cast<unsigned char>(pcm); wav[45+i*2] = static_cast<unsigned char>(pcm>>8);
        }
        return wav;
    }
    inline const std::array<std::vector<unsigned char>, 6>& VerdictSounds()
    {
        static const std::array<std::vector<unsigned char>, 6> sounds = {
            MakeVerdict(Verdict::Out), MakeVerdict(Verdict::Single), MakeVerdict(Verdict::Double),
            MakeVerdict(Verdict::Triple), MakeVerdict(Verdict::HomeRun), MakeVerdict(Verdict::Foul)};
        return sounds;
    }
    inline void Result(Verdict verdict)
    {
        PlaySoundW(reinterpret_cast<LPCWSTR>(VerdictSounds()[static_cast<int>(verdict)].data()), nullptr,
            SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
    inline std::vector<unsigned char> LoadSample(const char* path, std::vector<unsigned char> fallback)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file) return fallback;
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        return bytes.size() > 44 ? bytes : fallback;
    }

    inline bool UsesCatch2(std::string_view pitch)
    {
        return pitch == "FAST" || pitch == "F-FAST" || pitch == "P-FAST" ||
            pitch == "K-FAST" || pitch == "J-FAST" || pitch == "SINKER" ||
            pitch == "TWOSEAM" || pitch == "ONE-SEAM";
    }
    inline const std::array<std::vector<unsigned char>, 8>& Sounds()
    {
        static const std::array<std::vector<unsigned char>, 8> sounds = {
            LoadSample("Assets/Audio/bat-normal.wav", MakeContact(0.15f)), MakeContact(0.55f),
            LoadSample("Assets/Audio/bat-sweet.wav", MakeContact(1.0f)), MakeCue(false), MakeCue(true), MakeHomeRun(),
            LoadSample("Assets/Audio/catch-1.wav", MakeCatch()),
            LoadSample("Assets/Audio/catch-2.wav", MakeCatch())
        };
        return sounds;
    }
    inline void WarmUp() { (void)Sounds(); (void)VerdictSounds(); }
    inline void Stop() { PlaySoundW(nullptr, nullptr, 0); }
    inline void Catch(std::string_view pitch)
    {
        PlaySoundW(reinterpret_cast<LPCWSTR>(Sounds()[UsesCatch2(pitch) ? 7 : 6].data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
    inline void HomeRun()
    {
        PlaySoundW(reinterpret_cast<LPCWSTR>(Sounds()[5].data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
    inline void Cue(bool reward)
    {
        PlaySoundW(reinterpret_cast<LPCWSTR>(Sounds()[reward ? 4 : 3].data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
    inline void Contact(bool homeRun)
    {
        const auto& sound = Sounds()[homeRun ? 2 : 0];
        PlaySoundW(reinterpret_cast<LPCWSTR>(sound.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
}
