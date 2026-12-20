#pragma once
#include "Pitch/BaseballField.h"
#include "Pitch/PitchTunnelTrajectory.h"
#include <vector>
#include <string>
#include "Scene/Scene.h"
#include "Pitch/PitchCatalog.h"
#include "Pitch/PitchCameraController.h"

namespace PitchScenes
{
    class PitchAssetCache;
    class PitchTunnelScene final : public Scene
    {
    public:
        explicit PitchTunnelScene(PitchAssetCache& assets) : m_assets(assets) {}
        void GoBack() override;
        void Init() override;
        void Update(float deltaTime) override;
        void Draw() override;
    private:
        void BuildComparison();
        void ChangePlayer(int direction);
        void BuildPitchGroups();
        void ChangeGroupMember(bool reference, int direction);
        struct PitchEntry { int player; int pitch; };
        struct PitchGroup { std::string name; std::vector<PitchEntry> entries; };
        std::vector<PitchGroup> m_groups;
        bool m_samePitch = false;
        int m_group = 0;
        int m_referenceMember = 0;
        int m_comparedMember = 1;
        PitchEntry m_referenceEntry{};
        PitchEntry m_comparedEntry{};
        void ApplyView();
        void DrawMeasurements(float x, float y, float currentSeparation) const;
        int FastIndex(int player) const;
        bool Project(const Vector3& position, float& x, float& y) const;
        static constexpr float HOME_Z = PitchTunnelTrajectory::HomeZ;
        static constexpr float TUNNEL_Z = PitchTunnelTrajectory::TunnelZ;
        PitchAssetCache& m_assets;
        BattingCenterActivity m_centerActivity;
        int m_player = 0;
        int m_pitch = 1;
        int m_view = 0;
        PitchCameraController m_cameraController;
        float m_playTime = 0.0f;
        bool m_paused = false;
        bool m_matchTunnel = false;
        std::vector<int> m_choices;
        std::vector<Vector3> m_fast;
        std::vector<Vector3> m_breaking;
        Vector3 m_release{};
        Vector3 m_tunnel{};
        float m_fastSpeed = 0;
        float m_breakingSpeed = 0;
        std::optional<PitchTunnelTrajectory::PitchMovement> m_referenceMovement;
        std::optional<PitchTunnelTrajectory::PitchMovement> m_comparedMovement;
    };
}
