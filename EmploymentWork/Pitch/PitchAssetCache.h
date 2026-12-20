#pragma once

#include <array>
#include <memory>
#include "Rendering/Renderer.h"

class ObjModel;

namespace PitchScenes
{
    // 投球Sceneで共有する3Dモデルの所有者
    // Sceneは参照だけを受け取り、GPUリソースの生成・解放順はこのResource Managerへ集約する
    class PitchAssetCache final
    {
    public:
        PitchAssetCache();
        ~PitchAssetCache();

        PitchAssetCache(const PitchAssetCache&) = delete;
        PitchAssetCache& operator=(const PitchAssetCache&) = delete;

        void LoadGameplayAssets();
        void Release() noexcept;

        const ObjModel* GetBaseballModel() const noexcept;
        const ObjModel* GetBaseballBatModel() const noexcept;
        const Renderer::Texture* GetScoreboardTexture() const noexcept { return &m_scoreboardTexture; }
        const Renderer::Texture& GetResultFrameTexture() const noexcept { return m_resultFrameTexture; }
        const Renderer::Texture* GetPaperTexture() const noexcept { return &m_paperTexture; }
        const Renderer::Texture* GetPitchVideoFrame(int frame, bool underhand = false);
        void PreloadPitchVideo(bool underhand);
    private:
        struct VideoClip
        {
            std::array<Renderer::Texture, 120> frames;
            size_t length = frames.size();
        };
        std::unique_ptr<ObjModel> m_baseballModel;
        std::unique_ptr<ObjModel> m_baseballBatModel;
        Renderer::Texture m_scoreboardTexture;
        Renderer::Texture m_resultFrameTexture;
        Renderer::Texture m_paperTexture;
        VideoClip m_pitchVideo;
        VideoClip m_underhandVideo;
    };
}
