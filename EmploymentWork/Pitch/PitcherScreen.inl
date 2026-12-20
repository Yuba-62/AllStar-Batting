{
    // 上手投げと下手投げに合わせた投球アニメーションを選ぶ。
    const bool underhand = UsesUnderhandPitchVideo();
    constexpr float VIDEO_FPS = 30.0f;
    const float frameRemainder = m_battingControlMode == BattingControlMode::NineGrid
        ? Renderer::GetFrameRemainderSeconds() : 0.0f;
    const float seconds = GetPitcherVideoTime(frameRemainder);
    const int frame = std::clamp(static_cast<int>(seconds * VIDEO_FPS), 0, 119);
    if (const auto* texture = m_assets.GetPitchVideoFrame(frame, underhand))
    {
        // 切り出し映像360x360上のリリース手位置。選手の射出口へこの画素を重ねる。
        const float HAND_PIXEL_X = underhand ? 60.0f : 100.0f;
        const float HAND_PIXEL_Y = underhand ? 310.0f : 95.0f;
        constexpr float PIXELS_PER_METER = 180.0f;
        const float z = releasePoint.z + 0.09f;
        const float mirror = m_pitcherThrowHand == PitcherThrowHand::Right ? 1.0f : -1.0f;
        const float imageX0 = releasePoint.x + mirror * HAND_PIXEL_X / PIXELS_PER_METER;
        const float imageX1 = releasePoint.x + mirror * (HAND_PIXEL_X - 360.0f) / PIXELS_PER_METER;
        const float halfWidth = PITCHING_MACHINE_SIDE_METERS * 0.5f;
        const float left = (std::min)(halfWidth, (std::max)(imageX0, imageX1));
        const float right = (std::max)(-halfWidth, (std::min)(imageX0, imageX1));
        const float bottom = (std::max)(machineBottomY, releasePoint.y + (HAND_PIXEL_Y-360.0f)/PIXELS_PER_METER);
        const float top = (std::min)(machineBottomY+PITCHING_MACHINE_SIDE_METERS, releasePoint.y + HAND_PIXEL_Y/PIXELS_PER_METER);
        std::vector<Renderer::MeshVertex> mesh;
        const auto vertex = [&](float x, float y) {
            Renderer::MeshVertex p; p.position={x,y,z}; p.normal={0,0,1};
            p.u=(HAND_PIXEL_X + mirror*(releasePoint.x-x)*PIXELS_PER_METER)/360.0f;
            p.v=(HAND_PIXEL_Y + (releasePoint.y-y)*PIXELS_PER_METER)/360.0f;
            p.a=safeOpacity; return p;
        };
        const auto tl=vertex(left,top), tr=vertex(right,top);
        const auto bl=vertex(left,bottom), br=vertex(right,bottom);
        mesh={tl,tr,br,tl,br,bl};
        const float previousBrightness=Renderer::texturedScreenBrightness;
        Renderer::texturedScreenBrightness=(std::max)(0.001f,PITCHER_VIDEO_BRIGHTNESS);
        Renderer::DrawTexturedTriangleMesh(mesh,{},{},{1,1,1},texture,nullptr,nullptr,nullptr);
        Renderer::texturedScreenBrightness=previousBrightness;
    }
}
