#pragma once
#include "Engine/Object/GameObject.h"
#include <string>

class StageObject : public GameObject
{
private:
    std::string m_modelPath; // FBXのパスを保存

public:
    // コンストラクタでパスを受け取るように変更
    StageObject(ModelType* type, const std::string& path)
        : GameObject(type), m_modelPath(path) {
    }

    // パスを返す関数を追加
    std::string GetModelPath() const { return m_modelPath; }
};