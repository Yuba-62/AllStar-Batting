#pragma once

namespace PitchScenes::StrikeoutAudio
{
    // 周りの客の打球音。プレイヤーの通常打球音を1.0、無音を0.0とする。
    inline constexpr float NEIGHBOR_BAT_VOLUME = 0.22f;
    void PlayNeighborContact(unsigned bayIndex);
    enum class Surface { Board, Net, Ground, PanelHit };
    void Prepare();
    void Play(Surface surface);
    void Stop();
}
