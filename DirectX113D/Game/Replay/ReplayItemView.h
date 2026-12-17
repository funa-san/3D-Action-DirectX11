/**
 * @file ReplayItemView.h
 * @brief リプレイのアイテムの見せ方（コースの箱と、取り合いの出来事の一覧）
 * @details
 * 何をどう見せるかは ReplayItemTimeline が決め、ここはそれを箱に当てて描くのと、一覧を出すだけ。
 * 再生の時刻は持たない。「見る」を押されたら飛ぶ先の時刻を返し、飛ぶのはシーンに任せる。
 */
#pragma once
#include "Game/Replay/ReplayItemTimeline.h"
#include "Game/Item/ItemBoxField.h"

#include <DirectXMath.h>
#include <cstdint>
#include <optional>
#include <vector>

class StageManager;

class ReplayItemView
{
public:
    static constexpr int32_t JUMP_BEFORE_MS = 1000; ///< 取り合いの場面へ飛ぶ時、どれだけ前から見せるか

    /**
     * @brief 箱を置き、記録した出来事を読み込む（コースを読み込んだ後に呼ぶ）
     * @param device D3D11デバイス
     * @param stage コース（箱の置き場所を求めるのに使う）
     * @param events 記録した出来事
     * @param myClientId 記録した人のID
     */
    void Init(ID3D11Device* device, const StageManager& stage, const std::vector<ReplayItemEvent>& events, uint8_t myClientId);

    /// @brief 箱を、その時刻の見え方にする
    void Update(int32_t nowMs);

    /// @brief 出ている箱を描く（表示を切っていれば描かない）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, int32_t nowMs);

    /**
     * @brief 出来事の一覧を出す（Inspector のタブの中で呼ぶ）
     * @param nowMs 再生の時刻（まだ来ていない出来事を薄く出す）
     * @return 「見る」を押した時は、再生を始める時刻（場面の少し前）。押していなければ nullopt
     */
    std::optional<int32_t> DrawGUI(int32_t nowMs);

private:
    ReplayItemTimeline m_timeline; ///< 記録した出来事（見え方と一覧を決める）
    ItemBoxField m_boxes;          ///< コースの箱（見え方は m_timeline から当てる）
    bool m_isVisible = true;       ///< 箱を描くか
};