#pragma once

class Game
{
public:
    static bool Init();

    static void Uninit();

    static void Update(float deltaTime);

    // 1フレームごとにApplicationから呼ばれ
    static void Draw(float frameRemainderSeconds);
};


