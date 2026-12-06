/**
 * @file OilRenderer.h
 * @brief コースに置かれたオイルを描く（平たい円。置いた直後は落ちて広がり、消える前は薄くなる）
 * @details 何を描くかは OilSpots が持っている。このクラスは見た目だけ
 */
#pragma once
#include "Engine/Graphics/Model/Model.h"
#include "Game/Item/OilSpots.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <memory>

class OilRenderer
{
public:
    /// @brief 平たい円のモデルを作る
    bool Init(ID3D11Device* device);

    /**
     * @brief オイルを描く（半透明なので、不透明な物を描いた後に呼ぶ）
     * @param context DirectX のデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param spots 今あるオイル
     * @param nowLocalMs 今の時刻（広がる・消える演出に使う）
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj,
        const OilSpots& spots, uint32_t nowLocalMs) const;

private:
    static constexpr int DISC_SEGMENTS = 32;       ///< 円を何個の三角形で作るか
    static constexpr float FLOOR_OFFSET = 4.0f;    ///< 道から浮かせる高さ（道と重なってちらつかないように）
    static constexpr float START_SCALE = 0.3f;     ///< 置いた瞬間の大きさ（効き始めまでに 1 へ広がる）
    static constexpr float DRAW_ALPHA = 0.85f;     ///< 不透明度
    static constexpr uint32_t FADE_MS = 800;       ///< 消える前に薄くなっていく時間

    std::unique_ptr<Model> m_model;
};
