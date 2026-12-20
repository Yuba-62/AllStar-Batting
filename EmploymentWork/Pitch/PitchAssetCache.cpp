#include "Pitch/PitchAssetCache.h"

#include "Rendering/ObjModel.h"
#include <cstdio>

namespace PitchScenes
{
    namespace
    {
        // 読み込み直後の仮倍率。描画時にはモデルの実寸を測り、ボール7.3cm・バット85cmへ合わせる
        constexpr float BASEBALL_MODEL_LOAD_SCALE = 0.05f;
        constexpr float BASEBALL_BAT_MODEL_LOAD_SCALE = 0.01f;
    }

    PitchAssetCache::PitchAssetCache() = default;

    PitchAssetCache::~PitchAssetCache()
    {
        Release();
    }

    const Renderer::Texture* PitchAssetCache::GetPitchVideoFrame(int frame, bool underhand)
    {
        VideoClip& clip = underhand ? m_underhandVideo : m_pitchVideo;
        if (clip.length == 0) return nullptr;
        const size_t index = static_cast<size_t>(frame < 0 ? 0 : frame) % clip.length;
        const auto loadFrame = [&](size_t number)
        {
            auto& texture = clip.frames[number];
            if (texture.shaderResourceView) return true;
            char path[128];
            std::snprintf(path, sizeof(path), "Assets/PitchVideo/%sframe%03d.jpg",
                underhand ? "TakahashiRei/" : "", static_cast<int>(number) + 1);
            texture = Renderer::LoadTextureFromFile(path);
            return texture.shaderResourceView.Get() != nullptr;
        };
        if (loadFrame(index)) return &clip.frames[index];

        // 短いクリップは、存在する連続フレームの範囲でループする。
        clip.length = 0;
        while (clip.length < index && loadFrame(clip.length)) ++clip.length;
        return clip.length == 0 ? nullptr : &clip.frames[static_cast<size_t>(frame) % clip.length];
    }

    void PitchAssetCache::PreloadPitchVideo(bool underhand)
    {
        const auto& clip = underhand ? m_underhandVideo : m_pitchVideo;
        for (size_t frame = 0; frame < clip.length; ++frame)
            GetPitchVideoFrame(static_cast<int>(frame), underhand);
    }

    void PitchAssetCache::LoadGameplayAssets()
    {
        if (!m_resultFrameTexture.shaderResourceView)
            m_resultFrameTexture = Renderer::LoadTextureFromFile("Assets/UI/result-frame-copper-v1.png");
        if (!m_scoreboardTexture.shaderResourceView)
            m_scoreboardTexture = Renderer::LoadTextureFromFile("Assets/UI/scoreboard-enamel-v1.png");
        if (!m_paperTexture.shaderResourceView)
            m_paperTexture = Renderer::LoadTextureFromFile("Assets/UI/scorecard-paper-v1.png");
        if (!m_baseballModel || !m_baseballModel->IsLoaded())
        {
            m_baseballModel = std::make_unique<ObjModel>();
            // 同梱FBXは圧縮配列の独自展開に長時間かかり、その間ウィンドウが白く応答なしになる
            // 同じ形状・UV・縫い目材質を持つOBJを使う
            m_baseballModel->LoadFromObj(
                "Assets/Models/ball.obj",
                BASEBALL_MODEL_LOAD_SCALE);
        }

        if (!m_baseballBatModel || !m_baseballBatModel->IsLoaded())
        {
            m_baseballBatModel = std::make_unique<ObjModel>();
            m_baseballBatModel->LoadFromObj("Assets/Models/bat.obj", BASEBALL_BAT_MODEL_LOAD_SCALE);
        }
    }

    void PitchAssetCache::Release() noexcept
    {
        m_pitchVideo = {};
        m_underhandVideo = {};
        m_scoreboardTexture = {};
        m_resultFrameTexture = {};
        m_paperTexture = {};
        // Rendererより先にTextureを含むObjModelを破棄する
        m_baseballBatModel.reset();
        m_baseballModel.reset();
    }

    const ObjModel* PitchAssetCache::GetBaseballModel() const noexcept
    {
        return (m_baseballModel && m_baseballModel->IsLoaded()) ? m_baseballModel.get() : nullptr;
    }

    const ObjModel* PitchAssetCache::GetBaseballBatModel() const noexcept
    {
        return (m_baseballBatModel && m_baseballBatModel->IsLoaded()) ? m_baseballBatModel.get() : nullptr;
    }
}
