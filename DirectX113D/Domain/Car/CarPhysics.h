#pragma once
#include "Engine/Utility/TransformData.h"
#include "Domain/Car/CarInputState.h"

#include <DirectXMath.h>
#include <cmath>
#include <cstdint>
#include <string>

/**
 * @struct CarPhysicsParams
 * @brief 車の性能（car_physics.json の中身）
 * @details 全員が同じファイルを読むので、他車の先読みにも同じ値を使える
 */
struct CarPhysicsParams
{
    float acceleration = 0.5f;       ///< アクセル全開での1フレームあたりの加速量
    float maxSpeed = 50.0f;          ///< 最高速度（1フレームあたり）
    float turnSpeed = 1.5f;          ///< ハンドル全開での1フレームあたりの旋回量（度）
    float normalFriction = 0.95f;    ///< 横滑りの残り方（通常時）
    float driftFriction = 0.98f;     ///< 横滑りの残り方（滑り出した後）
    float handbrakeFriction = 0.90f; ///< 横滑りの残り方（サイドブレーキ中）
    float driftOversteer = 1.2f;     ///< サイドブレーキ中の曲がりの倍率
    float handbrakeDrag = 1.0f;      ///< 前への速さの残り方（サイドブレーキ中、1フレームあたり。1 なら減速しない）
};

/**
 * @struct CarPhysicsState
 * @brief 物理の1ステップが読み書きする車の状態
 * @details 次のステップに必要なのは位置・向き・速度だけ。
 * forwardSpeed と lateralSpeed は結果の記録で、次の計算には使わない
 */
struct CarPhysicsState
{
    float posX = 0.0f;         ///< 位置X
    float posZ = 0.0f;         ///< 位置Z
    float yawDeg = 0.0f;       ///< 車の向き（度）
    float velX = 0.0f;         ///< 速度X（1フレームあたり）
    float velZ = 0.0f;         ///< 速度Z（1フレームあたり）
    float forwardSpeed = 0.0f; ///< 前後方向の速さ（結果。前進で正、後退で負）
    float lateralSpeed = 0.0f; ///< 横滑りの速さ（結果。右へ滑ると正）
};

/**
 * @class CarPhysics
 * @brief 車両の物理挙動（加速、摩擦、横滑り）を計算する
 * @details
 * 計算そのものは状態を持たない Step にまとめ、自車の更新と他車の先読み（通信の層）で同じ式を使う。
 * ゲームと通信の両方が使うので、どちらにも属さない Domain の層に置く。描画も入力も知らない
 * （コンポーネントではない。自車では CarController が持つ）
 */
class CarPhysics
{
public:
    static constexpr float SLIDE_THRESHOLD = 5.0f; ///< この横滑り速度を超えたらドリフト状態とみなす

	/// @brief 車の性能ファイル
	static constexpr const char* CONFIG_PATH = "Asset/Config/car_physics.json";

    /**
     * @brief 車の状態を1ステップ進める（引数だけから結果を求める関数）
     * @param params 車の性能
     * @param state 今の状態
     * @param input 操作
     * @param isOnRoad 道路上か（外ならダートの減速と滑り）
     * @param dt 進める時間（秒）
     * @return 進めた後の状態
     */
    static CarPhysicsState Step(const CarPhysicsParams& params, const CarPhysicsState& state,
        const CarInputState& input, bool isOnRoad, float dt);

    /**
     * @brief 車の性能をJSONから読む（書かれていない項目は元の値のまま）
     * @param filePath 読むファイル
     * @param params 読んだ値を書き込む先
     * @return 読めたら true
     */
    static bool LoadParams(const std::string& filePath, CarPhysicsParams& params);

    /**
     * @brief 車の性能からハッシュを作る
     * @details
     * 他車のデッドレコニングは、相手も同じ性能で走る前提で同じ式を回す。
     * 入室の時にこの値を比べ、全員が同じ性能かをサーバーで確かめるのに使う。
     * ファイルの文字ではなく読んだ値から作るので、改行コードや書き方が違っても同じになる
     * @param params 車の性能
     * @return 値が同じなら、どの PC でも同じになる数
     */
    static uint32_t HashParams(const CarPhysicsParams& params);

    /// @brief 速度を 0 に戻す（性能はそのまま）
    void Init();

    /// @brief 車の性能をファイルから読み直す（開発用の調整画面から呼ぶ）
    void LoadConfig(const std::string& filePath) { LoadParams(filePath, m_params); }

    /// @brief 今の車の性能をファイルに書き出す（開発用の調整画面から呼ぶ）
    void SaveConfig(const std::string& filePath) const;

    /**
     * @brief 入力と地形情報を元に速度ベクトルを計算し、座標を更新する
     * @param dt デルタタイム
     * @param inputState プレイヤーまたはAIからの入力情報
     * @param allOffset 更新対象となるトランスフォームデータ
     * @param isOnRoad ダート(道外)判定フラグ
     */
    void Update(float dt, const CarInputState& inputState, TransformData* allOffset, bool isOnRoad);

    /// @brief 車の性能
    const CarPhysicsParams& GetParams() const { return m_params; }

    float GetVelocityX() const { return m_velocityX; }       ///< 速度X（1フレームあたり）
    float GetVelocityZ() const { return m_velocityZ; }       ///< 速度Z（1フレームあたり）
    float GetForwardSpeed() const { return m_forwardSpeed; } ///< 前後方向の速さ（前進で正、後退で負）

    /**
     * @brief 横滑りの速度を取得する（符号は滑っている向き）
     */
    float GetLateralSpeed() const { return m_lateralSpeed; }

    /**
     * @brief タイヤが滑っている（ドリフト中）かどうか
     */
    bool IsDrifting() const { return std::abs(m_lateralSpeed) > SLIDE_THRESHOLD; }

    /// @brief 他車とぶつかった時に、速度へ弾かれる勢いを足す
    void AddKnockback(float kx, float kz) { m_velocityX += kx; m_velocityZ += kz; }

    //! @name 開発用の調整画面（ImGui のスライダー）が直接書き換える性能の値
    //! @{
    float* GetAccelPtr() { return &m_params.acceleration; } ///< 加速度
    float* GetMaxSpeedPtr() { return &m_params.maxSpeed; }                 ///< 最高速
    float* GetTurnSpeedPtr() { return &m_params.turnSpeed; }               ///< ハンドル全開での1フレームあたりの旋回量（度）
    float* GetNormalFricPtr() { return &m_params.normalFriction; }         ///< 横滑りの残り方（通常時）
    float* GetDriftFricPtr() { return &m_params.driftFriction; }           ///< 横滑りの残り方（滑り出した後）
    float* GetHandbrakeFricPtr() { return &m_params.handbrakeFriction; }   ///< 横滑りの残り方（サイドブレーキ中）
    float* GetDriftOversteerPtr() { return &m_params.driftOversteer; }     ///< サイドブレーキ中の曲がりの倍率
    float* GetHandbrakeDragPtr() { return &m_params.handbrakeDrag; }       ///< 前への速さの残り方（サイドブレーキ中）
    //! @}

private:
    CarPhysicsParams m_params; ///< 車の性能

    float m_velocityX = 0.0f;    ///< 速度X（1フレームあたり）
    float m_velocityZ = 0.0f;    ///< 速度Z（1フレームあたり）
    float m_forwardSpeed = 0.0f; ///< 前後方向の速さ（結果の記録）
    float m_lateralSpeed = 0.0f; ///< 横滑りの速度（結果の記録。スモークの発生判定に使う）
};