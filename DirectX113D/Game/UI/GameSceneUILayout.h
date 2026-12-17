/**
 * @file GameSceneUILayout.h
 * @brief ゲーム中UIの配置・サイズをまとめた設定構造体
 * @details
 * ImGuiで調整してJSONへ保存する値を1つの型に集約したものです。
 * 描画クラスが調整値を直接抱えていると、描画ロジックとレイアウト定義が
 * 分離できずクラスが肥大化するため、データだけを切り出しています。
 */
#pragma once
#include <DirectXMath.h>
#include <string>
#include "RaceRules.h"

struct GameSceneUILayout
{
    // --- ラップカウンター ---
    DirectX::XMFLOAT2 lapPos = { 100.0f, 50.0f };
    float lapScale = 0.5f;
    DirectX::XMFLOAT2 lapSlashOffset = { 150.0f, 0.0f }; ///< 「/」のズレ
    DirectX::XMFLOAT2 lapMaxOffset = { 240.0f, 0.0f };   ///< 「3」のズレ

    // --- スピードメーター（右下の丸いメーター） ---
    // 中身の位置と大きさは、文字盤の画像（512px）の上での値。meterScale を変えると全体が一緒に伸び縮みする
    DirectX::XMFLOAT2 meterPos = { 1140.0f, 578.0f };      ///< メーターの中心（画面）
    float meterScale = 0.55f;                              ///< 文字盤と針の拡大率（0.55 で円の直径が約 250px）
    DirectX::XMFLOAT2 meterDigitOffset = { 0.0f, 78.0f };  ///< 数字の中心（文字盤の中心から。文字盤の上の px）
    float meterDigitScale = 0.5f;                          ///< 数字の大きさ（文字盤に対して）
    float meterDigitAdvance = 0.7f;                        ///< 数字の間隔（数字1マスの幅に対する割合）
    DirectX::XMFLOAT2 meterUnitOffset = { 0.0f, 122.0f };  ///< 「km/h」の中心（文字盤の中心から。文字盤の上の px）
    float meterUnitScale = 0.32f;                          ///< 「km/h」の大きさ（文字盤に対して）
    float meterNeedleSmoothSec = 0.06f;                    ///< 針が速さに追いつくまでの時間（大きいほどゆったり）

    // --- 順位表示 ---
    DirectX::XMFLOAT2 rankPos = { 1100.0f, 50.0f };
    float rankScale = 0.5f;

    // --- カウントダウン ---
    DirectX::XMFLOAT2 countdownPos = { 640.0f, 300.0f }; ///< 数字の中心（帯の中心 bandPos と同じにする）
    float countdownBaseScale = 0.42f;
    DirectX::XMFLOAT2 goOffset = { 0.0f, 0.0f };  ///< 「GO!」の中心を数字の中心からずらす量

    // --- GOAL表示 ---
    DirectX::XMFLOAT2 goalPos = { 640.0f, 300.0f }; ///< FINISH の中心（帯の中心と同じにする）
    float goalScale = 0.5f;
    DirectX::XMFLOAT2 goalOffset = { 0.0f, 0.0f }; ///< FINISH の中心をずらす量

    // --- リザルトのランキング表示（1位〜4位） ---
    DirectX::XMFLOAT2 resultRankPos[MAX_RACE_PLAYERS] = {
        { 640.0f, 220.0f }, { 640.0f, 340.0f }, { 640.0f, 460.0f }, { 640.0f, 580.0f }
    };
    float resultBarScale = 1.0f;

    DirectX::XMFLOAT2 resultPlayerOffset[MAX_RACE_PLAYERS] = {
        { -170.0f, 0.0f }, { -170.0f, 0.0f }, { -170.0f, 0.0f }, { -170.0f, 0.0f }
    };
    float resultPlayerScale[MAX_RACE_PLAYERS] = { 0.7f, 0.7f, 0.7f, 0.7f };

    DirectX::XMFLOAT2 resultTimeOffset[MAX_RACE_PLAYERS] = {
        { 30.0f, 0.0f }, { 30.0f, 0.0f }, { 30.0f, 0.0f }, { 30.0f, 0.0f }
    };
    float resultTimeScale[MAX_RACE_PLAYERS] = { 0.5f, 0.5f, 0.5f, 0.5f };
    float resultTimeSpacing[MAX_RACE_PLAYERS] = { 35.0f, 35.0f, 35.0f, 35.0f };

    // --- リザルトの選択UI ---
    DirectX::XMFLOAT2 selectBasePos = { 640.0f, 400.0f }; ///< 真ん中の選択肢の中心
    float selectSpacing = 72.0f;
    float selectScale = 0.6f;

    // ==========================================================
    // 数字の下に敷く板・小さな文字・速度の目盛り（UI2）
    // ==========================================================
    float plateAlpha = 0.7f;                                    ///< 黒い板の濃さ
    float labelScale = 0.5f;                                   ///< 「LAP」「km/h」「YOU」の大きさ

    DirectX::XMFLOAT2 lapPlatePos = { 1024.0f, 22.0f };         ///< 周回の板（左上の角）
    DirectX::XMFLOAT2 lapPlateScale = { 0.46f, 0.6f };
    DirectX::XMFLOAT2 lapLabelPos = { 1012.0f, 31.0f };         ///< 「LAP」

    DirectX::XMFLOAT2 rankPlatePos = { 1090.0f, 262.0f };      ///< 順位の板（右端まで）
    DirectX::XMFLOAT2 rankPlateScale = { 0.37f, 0.46f };

    // --- 順位表（左上の4人） ---
    DirectX::XMFLOAT2 standingsPos = { 24.0f, 22.0f };         ///< 1行目の左上
    float standingsRowSpacing = 44.0f;                         ///< 行の間隔
    float standingsRowShift = 8.0f;                            ///< 下の行ほど右へずらす量
    DirectX::XMFLOAT2 standingsPlateScale = { 0.56f, 0.4f };    ///< 1行の板の大きさ
    float standingsDigitScale = 0.3f;                          ///< 順位の数字
    float standingsChipScale = 0.5f;                           ///< P の札
    float standingsLinkX = 114.0f;                             ///< 回線の様子（ms と %）を出す位置（行の左端から）
    float standingsTextScale = 0.3f;                           ///< 回線の様子の文字の大きさ

    // --- アイテム（左下） ---
    DirectX::XMFLOAT2 itemPos = { 24.0f, 633.0f };             ///< 板の左上
    DirectX::XMFLOAT2 itemPlateScale = { 0.62f, 0.66f };        ///< 板の大きさ
    float itemIconScale = 0.42f;                                ///< 枠と印の大きさ
    float itemTextScale = 0.42f;                                ///< 文字の大きさ（下の小さい行はこの 0.8 倍）
    DirectX::XMFLOAT2 itemNoticeOffset = { 0.0f, -50.0f };     ///< お知らせの板の位置（アイテムの板の左上から）

    // --- 先読みの見比べ（上の真ん中。F3 の時だけ） ---
    DirectX::XMFLOAT2 comparePos = { 640.0f, 20.0f };          ///< 板の上の真ん中
    float compareScale = 0.5f;                                  ///< 方式の名前の大きさ（下の行はこの 0.8 倍）

    // --- カウントダウンとゴールの帯 ---
    DirectX::XMFLOAT2 bandPos = { 640.0f, 300.0f };            ///< 帯の中心
    DirectX::XMFLOAT2 bandScale = { 1.0f, 0.55f };
    float bandRotationDeg = -4.0f;                             ///< 帯の傾き（度）

    // --- リザルト ---
    float resultDimAlpha = 0.55f;                              ///< 後ろを暗くする量
    DirectX::XMFLOAT2 resultYouOffset = { 236.0f, 22.0f };     ///< 名前（YOU / BOT 1）の左上（帯の左上から）

    /**
     * @brief JSONから読み込む
     * @details ファイルが無い・壊れている場合は既定値のまま返します。
     */
    static GameSceneUILayout LoadOrDefault(const std::string& path);

    /**
     * @brief 現在の値をJSONへ書き出す
     */
    bool Save(const std::string& path) const;
};