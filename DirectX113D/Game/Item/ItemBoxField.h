/**
 * @file ItemBoxField.h
 * @brief コースに置いたアイテムの箱（置き場所・見えているか・車が触れたか）
 * @details
 * 置き場所は ItemRules.h の表（1周のうちどこか・中心線から横へのずれ）から、コースの中心線をたどって求める。
 * 進行度と同じ物差し（コースの点の番号の割合）で置くので、サーバーは進行度で「箱の近くにいたか」を確かめられる。
 * 触れたかは物理の1ステップごとに「車が動いた線分」と「箱の円」で調べ、触れた瞬間の時刻をステップの中で補間する
 * （ゴールラインを越えた瞬間と同じ考え方。物理の刻みは全員 GO にそろっているので、補間しないと同じ時刻になりやすい）。
 * 誰が取ったかは決めない（決めるのはサーバー、ソロではシーン）。通信は知らない
 */
#pragma once
#include "ItemRules.h"
#include "Engine/Graphics/Model/Model.h"

#include <DirectXMath.h>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>

class StageManager;

/// @brief 箱に触れたこと
struct ItemBoxTouch
{
    uint8_t boxId = 0;         ///< 触れた箱
    uint32_t touchLocalMs = 0; ///< 触れた瞬間のローカル時刻（ステップの中で補間した値）
};

class ItemBoxField
{
public:
    static constexpr float BOX_HALF_SIZE = 110.0f;   ///< 箱の半分の大きさ（ITEM_TOUCH_DISTANCE の内訳と同じ）
    static constexpr float FLOAT_HEIGHT = 170.0f;    ///< 道から箱の中心までの高さ
    static constexpr float SPIN_DEG_PER_SEC = 90.0f; ///< 箱が回る速さ
    static constexpr float DRAW_ALPHA = 0.9f;        ///< 箱の不透明度

    /**
     * @brief 箱を置き、見た目を作る（コースを読み込んだ後に呼ぶ）
     * @param device D3D11デバイス
     * @param stage コース（中心線と、ゴールラインの位置を使う）
     */
    void Init(ID3D11Device* device, const StageManager& stage);

    /// @brief すべての箱を出す（レースの始めに呼ぶ）
    void Reset();

    /**
     * @brief 物理の1ステップで、車が触れた箱を探す
     * @details 出ている箱だけを調べ、いくつか触れていたら一番早く触れた箱を返す
     * @param from ステップの前の車の位置（XZ）
     * @param to ステップの後の車の位置（XZ）
     * @param stepStartMs ステップが始まるローカル時刻
     * @param stepEndMs ステップが終わるローカル時刻（このステップが表す時刻）
     * @return 触れた箱と、触れた瞬間の時刻（触れていなければ nullopt）
     */
    std::optional<ItemBoxTouch> FindTouch(const DirectX::XMFLOAT2& from, const DirectX::XMFLOAT2& to,
        uint32_t stepStartMs, uint32_t stepEndMs) const;

    /// @brief 自分が触れた（取ったかはまだ分からない）。結果が来るまで隠す
    void MarkPending(uint8_t boxId);

    /**
     * @brief 自分の画面で他車が通った。見た目だけ先に隠す（出ている箱だけ）
     * @details 決めるのはサーバー。取った結果が届けば MarkTaken で確定し、届かないまま showAgainLocalMs が来たら出し直す
     *          （他車の請求が断られた時、その知らせは本人にしか届かない）
     * @param boxId 箱
     * @param showAgainLocalMs 結果が届かなかった時に出し直すローカル時刻
     */
    void MarkHiddenByOther(uint8_t boxId, uint32_t showAgainLocalMs);

    /**
     * @brief 誰かが取った。戻る時刻まで隠す
     * @param boxId 箱
     * @param respawnLocalMs 戻るローカル時刻（全員の画面で同じ時刻になるよう、サーバーが決めた時刻を直した値）
     */
    void MarkTaken(uint8_t boxId, uint32_t respawnLocalMs);

    /// @brief 誰も取っていなかった（仮に隠していたのを戻す）
    void MarkAvailable(uint8_t boxId);

    /// @brief 戻る時刻が来た箱と、他車が通って隠したまま結果が来なかった箱を出す（毎フレーム、物理の前に呼ぶ）
    void Update(uint32_t nowLocalMs);

    /// @brief 箱が出ているか（描いていて、触れられる）
    bool IsAvailable(uint8_t boxId) const { return boxId < m_boxes.size() && m_boxes[boxId].state == BoxState::Available; }

    /**
     * @brief 出ている箱を描く
     * @param context DirectX のデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param nowLocalMs 今のローカル時刻（箱を回すのに使う）
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, uint32_t nowLocalMs);

    /// @brief 箱の位置
    const DirectX::XMFLOAT3& GetPosition(uint8_t boxId) const { return m_boxes[boxId].pos; }

private:
    /// @brief 箱の状態
    enum class BoxState : uint8_t
    {
        Available, ///< 出ている
        Pending,       ///< 自分が触れて、結果を待っている（隠す）
        HiddenByOther, ///< 他車が通った。結果を待つ間、見た目だけ隠す（自分も触れない）
        Taken,         ///< 取られた（戻る時刻まで隠す）
    };

    /// @brief 箱1つ分
    struct Box
    {
        DirectX::XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };
        BoxState state = BoxState::Available;
        uint32_t respawnLocalMs = 0; ///< Taken：戻る時刻。HiddenByOther：結果が来なければ出し直す時刻
    };

    std::array<Box, ITEM_BOX_COUNT> m_boxes{};
    std::unique_ptr<Model> m_model; ///< 箱の見た目（全部の箱で使い回す）

    /**
     * @brief 置き場所の表から、コースの上の位置を求める
     * @details 進行度と同じく「ゴールラインの点の番号 ＋ 1周の割合 × 点の数」の所を、前後の点の間で補間する
     */
    static DirectX::XMFLOAT3 ComputePosition(const StageManager& stage, const ItemBoxPlacement& placement);

    /**
     * @brief 線分が円に入る所を、線分の割合で求める
     * @return 0〜1（始めから円の中なら 0）。入らなければ nullopt
     */
    static std::optional<float> FindEnterFraction(const DirectX::XMFLOAT2& from, const DirectX::XMFLOAT2& to,
        const DirectX::XMFLOAT2& center, float radius);

    /// @brief 箱の見た目（立方体）を作る
    bool CreateBoxModel(ID3D11Device* device);
};