/**
 * @file CollisionBoxOverlay.h
 * @brief 車同士の当たり判定の箱を、ゲーム画面の上に線で描く（開発用）
 * @details
 * 判定に使った箱（RemoteCarCollision::GetDebugBoxes）をカメラで画面の位置に直し、ImGui の背景に描く。
 * 3D の描画の仕組みに手を入れずに済み、色も自由に付けられる。ImGui のウィンドウより下、ゲーム画面より上に出る
 */
#pragma once
#include <DirectXMath.h>
#include <cstdint>

struct ScreenLayout;

namespace CollisionBoxOverlay
{
    /**
     * @brief 判定の箱を描く（開発用の画面で「判定の箱を表示」がオンの時だけ）
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param layout ゲーム画面が出ている所（黒帯を除いた範囲）
     * @param nowMs 今の時刻（当たった色を少しの間残す）
     */
    void Draw(const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj, const ScreenLayout& layout, uint32_t nowMs);
}
