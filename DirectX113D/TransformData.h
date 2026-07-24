#pragma once

/**
 * @brief 3Dモデルの位置・回転・スケールをまとめたデータ構造体
 */
struct TransformData {
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f;
    float scale = 1.0f;
};