#pragma once

namespace PitchScenes
{
    // Renderer終了前に、投球Sceneの共有モデルをまとめて解放する
    void ReleaseBaseballModelCache();

    enum class TitleMenu { Main, Games, BattingSpeed, Practice, Quiz, LadderSpeed };
    void ChangeToTitleScene(TitleMenu menu = TitleMenu::Main, int selected = 0);
}


