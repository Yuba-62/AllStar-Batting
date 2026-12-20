#pragma once

#include <memory>

namespace PitchScenes
{
    // 手動投球と自動投球の「変わる部分」だけを表すStrategy
    class IPitchModeStrategy
    {
    public:
        virtual ~IPitchModeStrategy() = default;

        virtual bool UsesRandomPitchSelection() const noexcept = 0;

        // 投球前の予測軌道を表示するかどうか
        virtual bool ShowsTrajectoryPreview() const noexcept = 0;

        virtual const char* GetDisplayName() const noexcept = 0;
    };

    std::unique_ptr<IPitchModeStrategy> CreateManualPitchModeStrategy();
    std::unique_ptr<IPitchModeStrategy> CreateAutoPitchModeStrategy();
}


