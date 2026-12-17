/**
 * @file RemoteCarManager.h
 * @brief 他車の一覧（ゲーム側。他車の GameObject を持ち、届いた状態を反映して描く）
 * @details
 * 通信は知らない。通信の層が直した RemoteCarState を、シーンから受け取るだけ。
 * 他車は自車と同じく「動かす部品＋見た目の部品」の1つの GameObject で、作り方は CarFactory が決める。
 * 先読みの方式の切り替えと、先読みのずれの計測もここで行う（どちらも車の動きの話なので）
 */
#pragma once
#include "Engine/Object/GameObject.h"
#include "Game/RemoteCar/RemoteCarDrive.h"
#include "Game/Car/CarModelComponent.h"
#include "Domain/Car/RemoteCarState.h"
#include "Game/RemoteCar/PredictionErrorMeter.h"
#include "Domain/Car/RemotePrediction.h"
#include "Domain/Car/CarPhysics.h"
#include "Game/Car/CarPartsTransforms.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

class RemoteCarManager
{
public:
    /// @brief 他車1台（持ち主は object。drive と model は object に付いた部品を指すだけ）
    struct RemoteCar
    {
        std::unique_ptr<GameObject> object; ///< 車本体
        RemoteCarDrive* drive = nullptr;    ///< 動かす部品（届いた状態と先読み）
        CarModelComponent* model = nullptr; ///< 見た目の部品（車体と4つのタイヤ）
    };

    using CarMap = std::unordered_map<uint8_t, RemoteCar>; ///< IDごとの他車

    /**
     * @brief 先読みに使う車の性能を設定する
     * @param params 車の性能（全員が同じ car_physics.json を読む）
     */
    void SetCarParams(const CarPhysicsParams& params);

    /**
     * @brief 届いた状態を他車へ反映する（初めて届いた人の車はここで作る）
     * @param states このフレームに届いた状態（古いもの・部屋にいない人のものは通信の層で除いてある）
     * @param conditions ずれの計測と一緒に残す条件（この端末に掛けている悪い回線の再現）
     * @param device 他車モデルの生成に使う
     * @param allScale 車全体の拡大率
     * @param parts 車パーツの基準姿勢
     */
    void ApplyStates(const std::vector<RemoteCarState>& states, const PredictionErrorMeter::Conditions& conditions,
        ID3D11Device* device, float allScale, const CarPartsTransforms& parts);

    /**
     * @brief 部屋にいない人の車と、計測の履歴を捨てる（退出した人）
     * @param players 部屋にいる人のID
     */
    void RemoveCarsNotIn(const std::vector<uint8_t>& players);

    /**
     * @brief 他車を描く時刻の姿勢にして、タイヤの動きを進める（物理の後に毎フレーム呼ぶ）
     * @details 自車は補間で「今 − 1ステップ」を描いているので、他車も同じ時刻で描く
     * @param frameNowMs このフレームの現在時刻
     * @param dt フレームの経過時間（タイヤの回転などの見た目を進める）
     */
    void UpdateDisplay(uint32_t frameNowMs, float dt);

    /**
     * @brief 他車を描画する
     * @param context DirectX のデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param showGhost 届いたままの位置も半透明で描くか（遅延の確認用）
     * @param carAlpha 予想した位置に描く車の不透明度（リプレイで「相手の画面での自車」を、本当の自車と重ねて薄く描く時に使う）
     * @param skipId 描かない車（bot の視点で、その bot を本当の位置に描き直す時に使う）
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, bool showGhost, float carAlpha = 1.0f,
        std::optional<uint8_t> skipId = std::nullopt);

    /// @brief 他車と計測の履歴を捨てる（計測の集計は残す）
    void Clear();

    /// @brief 先読みの方式の切り替え・描く時刻・ずれの計測結果を表示する
    void DrawDebugGUI();

    /// @brief 他車の一覧
    const CarMap& GetCars() const { return m_cars; }

    /**
     * @brief 指定した位置から、一番近い他車までの距離（画面に描いている位置で測る）
     * @param posX 位置X
     * @param posZ 位置Z
     * @return 距離（他車がいなければ大きな値）
     */
    float GetNearestDistance(float posX, float posZ) const;

    /**
     * @brief 表示に使う先読みの方式を、今いる車にもこれから現れる車にも設定する
     * @param mode 方式
     */
    void SetPredictionMode(RemotePrediction::Mode mode);

    /// @brief 表示に使っている先読みの方式
    RemotePrediction::Mode GetPredictionMode() const { return m_predictionMode; }

    /// @brief 最後の UpdateDisplay で他車を描いた時刻（見比べのデモで、本当の位置を同じ時刻で求めるため）
    uint32_t GetDisplayMs() const { return m_displayMs; }

private:
    static constexpr float FINISHED_ALPHA = 0.2f; ///< ゴールした車の不透明度（すり抜けることが見て分かるように）
    static constexpr float GHOST_ALPHA = 0.3f;    ///< 届いたままの位置に描く車の不透明度

    CarMap m_cars;                          ///< 他車
    PredictionErrorMeter m_predictionMeter; ///< 先読みがどれだけ外れたかを測る
    CarPhysicsParams m_carParams;           ///< 先読みに使う車の性能
    /// 表示に使う先読みの方式
    RemotePrediction::Mode m_predictionMode = RemotePrediction::Mode::Physics;
    /// 他車を自車と同じ時刻で描くか（切ると「今」で描く。デバッグUIで違いを見せるため）
    bool m_isAlignedWithLocalCar = true;
    uint32_t m_displayMs = 0; ///< 最後に他車を描いた時刻

    /**
     * @brief その人の車を探し、いなければ作る
     * @param id 持ち主のID
     * @param device 他車モデルの生成に使う
     * @param allScale 車全体の拡大率
     * @param parts 車パーツの基準姿勢
     * @return その人の車の、動かす部品
     */
    RemoteCarDrive& FindOrCreateCar(uint8_t id, ID3D11Device* device, float allScale, const CarPartsTransforms& parts);
};