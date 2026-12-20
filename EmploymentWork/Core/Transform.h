#pragma once

#include "Core/Vector3.h"

// GameObjectの空間情報をまとめる構造体
struct Transform
{
    // 例: position.x += 1.0f; とすれば右方向へ移動する、という使い方を想定する
    Vector3 position = {};

    Vector3 rotation = {};

    Vector3 scale = { 1.0f, 1.0f, 1.0f };
};


