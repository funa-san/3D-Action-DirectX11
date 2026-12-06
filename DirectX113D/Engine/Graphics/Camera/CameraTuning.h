/**
 * @file CameraTuning.h
 * @brief 追うカメラの調整値（通常・加速・曲がる・ダッシュ）と、その JSON の読み書き
 * @details
 * カメラの動き方を決める数字をここにまとめ、開発用の ImGui で触って camera.json に保存できるようにする。
 * 基本は車の真後ろに付き、曲がっている時だけ外側へ少しずらして、斜め後ろから車の側面を見せる。ダッシュの効きの既定値は 0。
 * 通常時の距離と高さは、前から transform.json に入っていたので CameraComponent が持ち、保存の時だけここに一緒に書く
 */
#pragma once
#include <string>

struct CameraTuning
{
    // ---- 通常 ----
    float fovDeg = 45.0f;               ///< 画角（度）
    float lookHeightRatio = 0.3f;       ///< 注視点を車の上へずらす量（カメラの高さに対する割合）
    float yawSmoothTime = 0.35f;        ///< 車の真後ろへ追いつくまでのおおよその時間（秒。小さいほどぴったり付き、大きいほどゆったり）
    float yawSmoothTimeCinematic = 1.0f; ///< スタートの演出中の回り込みの時間（秒）

    // ---- 加速（速さで後ろへ引く）----
    float pullbackMax = 300.0f;         ///< 最高速で後ろへ引く距離
    float pullbackStartRatio = 0.3f;    ///< 引き始める速さ（最高速に対する割合）
    float pullbackFullSpeed = 57.5f;    ///< 引き量が最大になる速さ（1フレームに進む距離）
    float distanceFollow = 0.05f;       ///< 距離が目標へ近づく速さ
    float speedFovAdd = 0.0f;           ///< 最高速で画角を広げる量（度）

    // ---- 曲がる（斜め後ろから車の側面を見る）----
    float cornerYawDeg = 10.0f;         ///< 曲がっている時に、真後ろからずらす角度（度。曲がる向きの外側から見る）
    float cornerFullYawRateDeg = 90.0f; ///< この速さ（度/秒）で車が向きを変えると、上の角度いっぱいまでずらす
    float cornerSmoothTime = 0.6f;      ///< 斜めの角度が付く・戻るまでのおおよその時間（秒。大きいほど A / D の切り替えでゆっくり動く）

    // ---- ダッシュ（アイテム）----
    float boostDistanceAdd = 0.0f;      ///< ダッシュ中に足す距離
    float boostHeightAdd = 0.0f;        ///< ダッシュ中に足す高さ
    float boostFovAdd = 0.0f;           ///< ダッシュ中に広げる画角（度）
    float boostFollowIn = 0.15f;        ///< ダッシュが始まった時に効きが立ち上がる速さ
    float boostFollowOut = 0.05f;       ///< ダッシュが終わった時に戻る速さ

    // ---- 画角 ----
    float fovFollow = 0.08f;            ///< 画角が目標へ近づく速さ
};

namespace CameraTuningFile
{
    /// @brief 保存先（ゲームの実行フォルダからの相対パス）
    inline constexpr const char* DEFAULT_PATH = "Asset/Config/camera.json";

    /**
     * @brief JSON から読む
     * @details 無い項目や形の違う項目は、渡された値のまま残す（手で書き換えたファイルでも落ちない）
     * @param path 読むファイル
     * @param outTuning 読んだ値を書き込む先（ファイルに無い項目はそのまま）
     * @param outDistance 通常時の距離（ファイルにあれば上書き）
     * @param outHeight 通常時の高さ（ファイルにあれば上書き）
     * @return ファイルを読めたら true
     */
    bool Load(const std::string& path, CameraTuning& outTuning, float& outDistance, float& outHeight);

    /**
     * @brief JSON に書く
     * @return 書けたら true
     */
    bool Save(const std::string& path, const CameraTuning& tuning, float distance, float height);
}
