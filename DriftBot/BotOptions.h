/**
 * @file BotOptions.h
 * @brief bot の起動オプション（コマンドラインから読む）
 * @details
 * 同じ実行ファイルのまま「人数」「レース数」「悪い回線」を変えて回せるように、すべて引数で渡す。
 * 読めない値は既定値で黙って続けず、エラーにして止める（意図と違う条件で測った数字は、測っていないより悪い）
 */
#pragma once
#include <cstdint>
#include <optional>
#include <string>

struct BotOptions
{
    static constexpr int MAX_BOTS = 4;  ///< 部屋の定員（サーバーの MatchRoom::MAX_MEMBERS と同じ）
    static constexpr int MAX_ROOMS = 4; ///< 部屋の数（NetworkPacket.h の ROOM_COUNT と同じ）

    std::string serverIp = "127.0.0.1"; ///< 接続先
    uint16_t serverPort = 50000;        ///< ポート（TCP/UDP 共通）
    int botCount = 4;                   ///< 同時に動かす bot の数
    int raceCount = 3;                  ///< 1つの bot が走るレースの数
    uint32_t carParamsHash = 0;         ///< Join に載せる車の性能のハッシュ（サーバーが公式の値で起動しているなら合わせる）
    uint8_t roomId = 0xFF;              ///< 入る部屋（0 から。0xFF = NO_ROOM ならおまかせ）

    float speedPerSec = 3000.0f;        ///< 走る速さ（サーバーが認める最高速 3450/秒 より少し遅い）
    float lapLength = 82000.0f;         ///< 1周の長さ（今のコースとほぼ同じ。短くするとレースが早く終わる）
    float sendRateHz = 20.0f;           ///< 座標を送る回数（1秒あたり）

    float lossRate = 0.0f;              ///< 送る座標を捨てる割合（0〜1）
    uint32_t delayMs = 0;               ///< 送る座標を遅らせる時間
    uint32_t jitterMs = 0;              ///< 遅らせる時間の揺れの最大

    uint32_t timeoutSec = 900;          ///< これを過ぎても終わらなければ失敗として止める

    std::string label;                  ///< この計測の名前（例: "aws-tokyo"。CSV で、どの条件の行かを見分ける）
    std::string csvPath;                ///< 1回の計測を1行にまとめて足していく CSV（空なら書かない）
    std::string samplesPath;            ///< 計測値を時刻つきで全部書く CSV（空なら書かない。時間の流れでグラフにする時に使う）

    /**
     * @brief コマンドライン引数を読む
     * @param argc, argv main の引数
     * @param outError 読めなかった時の理由
     * @return 読めた設定（--help の時と、読めなかった時は空）
     */
    static std::optional<BotOptions> Parse(int argc, char* argv[], std::string& outError);

    /// @brief 使い方を表示する
    static void PrintUsage();

    /// @brief 悪い回線を再現しているか
    bool HasImpairment() const { return lossRate > 0.0f || delayMs > 0 || jitterMs > 0; }
};
