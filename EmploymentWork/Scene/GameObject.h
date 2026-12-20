#pragma once

#include "Core/Transform.h"

// プレイヤー、敵、弾、背景オブジェクトなどは、今後このGameObjectを継承して作る想定
class GameObject
{
public:
    // これにより、GameObject*やunique_ptr<GameObject>経由で消しても派生クラスのデストラクタが呼ばれ
    virtual ~GameObject() = default;

    virtual void Start();

    // deltaTimeには1フレーム分の経過時間が秒単位で入る
    virtual void Update(float deltaTime);

    virtual void Draw();

    // 例: GetTransform().position.x += 1.0f; のように使える
    Transform& GetTransform();

    // constなGameObjectからも位置などを確認できるようにする
    const Transform& GetTransform() const;

    void SetActive(bool active);

    bool IsActive() const;

private:
    Transform m_transform = {};

    bool m_active = true;
};


