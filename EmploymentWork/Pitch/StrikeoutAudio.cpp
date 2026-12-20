#include "Pitch/StrikeoutAudio.h"
#include "Pitch/StrikeoutAudioResources.h"

#include <Windows.h>
#include <mmsystem.h>
#include <xaudio2.h>
#include <array>
#include <cstdint>
#include <cstring>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ole32.lib")

namespace PitchScenes::StrikeoutAudio
{
namespace
{
    struct ImpactSample
    {
        const BYTE* wav = nullptr;
        XAUDIO2_BUFFER buffer{};
        WAVEFORMATEX format{};
        IXAudio2SourceVoice* voice = nullptr;
    };

    ImpactSample ReadEmbeddedWave(int id)
    {
        ImpactSample sample;
        const HMODULE module = GetModuleHandleW(nullptr);
        const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10)); // RCDATA
        if (!resource) return sample;
        const auto* bytes = static_cast<const BYTE*>(LockResource(LoadResource(module, resource)));
        const size_t size = SizeofResource(module, resource);
        if (!bytes || size < 12 || std::memcmp(bytes,"RIFF",4) || std::memcmp(bytes+8,"WAVE",4))
            return sample;

        sample.wav = bytes;
        for (size_t offset = 12; offset+8 <= size;)
        {
            const BYTE* chunk = bytes + offset;
            uint32_t length = 0;
            std::memcpy(&length,chunk+4,sizeof(length));
            if (length > size-offset-8) break;
            if (std::memcmp(chunk,"fmt ",4)==0 && length >= 16)
                std::memcpy(&sample.format,chunk+8,16); // PCM の fmt チャンクには cbSize がない。
            else if (std::memcmp(chunk,"data",4)==0 && length > 0)
            {
                sample.buffer.pAudioData = chunk+8;
                sample.buffer.AudioBytes = length;
                sample.buffer.Flags = XAUDIO2_END_OF_STREAM;
            }
            offset += 8 + length + (length & 1u); // RIFF チャンクは偶数バイト境界。
        }
        return sample;
    }

    class ImpactPlayback
    {
    public:
        ~ImpactPlayback()
        {
            Stop();
        }

        void Prepare()
        {
            if (m_prepared) return;
            m_prepared = true;

            // 描画側のCOM初期化に依存せず、出力を開いている間だけ参照を保持する。
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            m_ownsCom = SUCCEEDED(com);
            if (!m_ownsCom && com != RPC_E_CHANGED_MODE) return;
            if (FAILED(XAudio2Create(&m_engine)) ||
                FAILED(m_engine->CreateMasteringVoice(&m_master))) return;

            for (auto& sample : m_samples)
            {
                if (sample.format.wFormatTag != WAVE_FORMAT_PCM || !sample.buffer.AudioBytes)
                    continue;
                m_engine->CreateSourceVoice(&sample.voice, &sample.format);
            }
            for (auto& sample : m_neighborHits)
            {
                if (sample.buffer.AudioBytes && SUCCEEDED(m_engine->CreateSourceVoice(&sample.voice, &sample.format)))
                    sample.voice->SetVolume(NEIGHBOR_BAT_VOLUME);
            }
        }

        void PlayNeighborContact(unsigned index)
        {
            if (index >= m_neighborHits.size() || NEIGHBOR_BAT_VOLUME <= 0.f) return;
            Prepare();
            if (m_neighborHits[index].voice) PlayVoice(m_neighborHits[index]);
        }

        void Play(Surface surface)
        {
            Prepare();
            auto& sample = m_samples[static_cast<size_t>(surface)];
            if (sample.voice)
            {
                if (PlayVoice(sample)) return;
                sample.voice->DestroyVoice();
                sample.voice = nullptr;
            }
            if (sample.wav)
                m_playingFallback = PlaySoundW(reinterpret_cast<LPCWSTR>(sample.wav), nullptr,
                    SND_MEMORY | SND_ASYNC | SND_NODEFAULT) != FALSE;
        }

        void Stop()
        {
            if (m_playingFallback)
            {
                PlaySoundW(nullptr, nullptr, 0);
                m_playingFallback = false;
            }
            for (auto& sample : m_samples)
            {
                if (sample.voice) sample.voice->DestroyVoice();
                sample.voice = nullptr;
            }
            for (auto& sample : m_neighborHits)
            {
                if (sample.voice) sample.voice->DestroyVoice();
                sample.voice = nullptr;
            }
            if (m_master) m_master->DestroyVoice();
            if (m_engine) m_engine->Release();
            m_master = nullptr;
            m_engine = nullptr;
            if (m_ownsCom) CoUninitialize();
            m_ownsCom = false;
            m_prepared = false;
        }

    private:
        static bool PlayVoice(const ImpactSample& sample)
        {
            XAUDIO2_VOICE_STATE state{};
            sample.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            // 同じ面に再衝突したら古い音を待たずに先頭から鳴らす。
            if (state.BuffersQueued &&
                (FAILED(sample.voice->Stop()) || FAILED(sample.voice->FlushSourceBuffers())))
                return false;

            // バッファ投入と再生開始の両方を確認してから、再生成功とする。
            return SUCCEEDED(sample.voice->SubmitSourceBuffer(&sample.buffer)) &&
                   SUCCEEDED(sample.voice->Start());
        }

        IXAudio2* m_engine = nullptr;
        IXAudio2MasteringVoice* m_master = nullptr;
        bool m_ownsCom = false;
        bool m_prepared = false;
        bool m_playingFallback = false;
        std::array<ImpactSample,4> m_neighborHits = [] {
            std::array<ImpactSample,4> samples;
            samples.fill(ReadEmbeddedWave(IDR_NEIGHBOR_BAT_CONTACT));
            return samples;
        }();
        std::array<ImpactSample,4> m_samples{
            ReadEmbeddedWave(IDR_STRIKEOUT_BOARD), ReadEmbeddedWave(IDR_STRIKEOUT_NET),
            ReadEmbeddedWave(IDR_STRIKEOUT_GROUND), ReadEmbeddedWave(IDR_STRIKEOUT_PANEL_HIT)};
    };

    ImpactPlayback& Playback()
    {
        static ImpactPlayback playback;
        return playback;
    }
}

void Prepare() { Playback().Prepare(); }
void PlayNeighborContact(unsigned index) { Playback().PlayNeighborContact(index); }
void Play(Surface surface) { Playback().Play(surface); }
void Stop() { Playback().Stop(); }
}
