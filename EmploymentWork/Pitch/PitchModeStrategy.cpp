#include "Pitch/PitchModeStrategy.h"

namespace PitchScenes
{
    namespace
    {
        class ManualPitchModeStrategy final : public IPitchModeStrategy
        {
        public:
            bool UsesRandomPitchSelection() const noexcept override { return false; }
            bool ShowsTrajectoryPreview() const noexcept override { return true; }
            const char* GetDisplayName() const noexcept override { return "手動"; }
        };

        class AutoPitchModeStrategy final : public IPitchModeStrategy
        {
        public:
            bool UsesRandomPitchSelection() const noexcept override { return true; }
            bool ShowsTrajectoryPreview() const noexcept override { return false; }
            const char* GetDisplayName() const noexcept override { return "自動"; }
        };
    }

    std::unique_ptr<IPitchModeStrategy> CreateManualPitchModeStrategy()
    {
        return std::make_unique<ManualPitchModeStrategy>();
    }

    std::unique_ptr<IPitchModeStrategy> CreateAutoPitchModeStrategy()
    {
        return std::make_unique<AutoPitchModeStrategy>();
    }
}

