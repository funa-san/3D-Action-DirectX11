#pragma once
#include "Component.h"

// 前方宣言（cpp側で実体をインクルードする）
class GameObject;

class TestRotateComponent : public Component
{
public:
    void Update() override;
};