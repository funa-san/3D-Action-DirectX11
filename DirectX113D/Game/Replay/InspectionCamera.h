/**
 * @file InspectionCamera.h
 * @brief 車を横・真上から見るカメラ（届いたままの位置と、予想した位置のずれを見るため）
 * @details
 * 後ろから追うカメラでは、前後のずれが奥行きの向きに重なるので、ほとんど見えない。
 * 横から見ると前後のずれが、真上から見ると前後と横のずれが、画面の上にそのままの長さで出る。
 * カメラの行列を作るだけで、どの車を見るかは呼び出し側が決める（リプレイ以外の画面でも使える）。
 */
#pragma once
#include <DirectXMath.h>

class CameraComponent;

class InspectionCamera
{
public:
    /// @brief カメラの置き方
    enum class Mode
    {
        Follow, ///< 後ろから追う（ゲーム本編と同じ。CameraComponent の追従に任せる）
        Side,   ///< 横から（前後のずれが見える）
        Top,    ///< 真上から（前後と横のずれが見える）
    };

    /// @brief 見る車
    struct Subject
    {
        DirectX::XMFLOAT3 position{};      ///< 画面に描いている位置（予想した位置）
        float courseDeg = 0.0f;            ///< 進んでいる向き（度。0 で +Z）
        bool hasGhost = false;             ///< 届いたままの位置（ゴースト）も見せるか
        DirectX::XMFLOAT3 ghostPosition{}; ///< 届いたままの位置
    };

    Mode GetMode() const { return m_mode; } ///< 今の置き方

    /// @brief 置き方を順に切り替える（後ろ → 横 → 真上 → 後ろ）
    void CycleMode();

    /// @brief 見る車が変わった時に呼ぶ（向きと画面への収め方を、寄せずに新しい車へすぐ合わせる）
    void ResetHeading()
    {
        m_hasHeading = false;
        m_hasFraming = false;
    }

    /**
     * @brief 横・真上から見る行列を作り、カメラに書き込む（後ろから追う時は何もしない）
     * @param subject 見る車
     * @param dt フレームの経過時間（向きを少しずつ寄せるのに使う）
     * @param camera 書き込む先のカメラ
     */
    void Apply(const Subject& subject, float dt, CameraComponent& camera);

    /// @brief 置き方・距離・高さなどの設定を描く
    void DrawGUI();

private:
    static constexpr float HEADING_SMOOTH_SEC = 0.3f; ///< 向きを寄せる速さ（ドリフト中にカメラが振り回されないように）
    /// 2台を画面に収めるための「中心のずらし」と「離れる量」を寄せる速さ
    /// （ゴーストはパケットが届くたびに飛ぶので、そのまま使うとカメラも一緒に飛ぶ。ゆっくり寄せて平らにする）
    static constexpr float FRAMING_SMOOTH_SEC = 0.5f;
    static constexpr float FIT_MARGIN = 600.0f;       ///< 2台が画面に入るように足す余白（車の長さの約2台分）

    Mode m_mode = Mode::Follow;
    float m_distance = 900.0f;     ///< 車からカメラまでの距離
    float m_sideHeight = 80.0f;    ///< 横から見る時の高さ（低いほど真横から）
    bool m_isOppositeSide = false; ///< 横から見る時に、左側から見るか
    bool m_isHeadingLocked = false; ///< 向きを今のまま止めるか（ずれだけが動いて見える）
    bool m_isAutoFit = true;       ///< ずれが大きい時は、2台が入るまで離れるか

    bool m_hasHeading = false;     ///< 向きを決めたか
    float m_headingDeg = 0.0f;     ///< カメラが基準にしている向き

    bool m_hasFraming = false;              ///< 画面への収め方を決めたか
    DirectX::XMFLOAT3 m_framingOffset{};    ///< 見る車から、画面の中心までのずらし（寄せた後）
    float m_framingSeparation = 0.0f;       ///< 2台の間の長さ（寄せた後）
};