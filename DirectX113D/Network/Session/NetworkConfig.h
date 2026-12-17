/**
 * @brief 接続先などの通信設定をJSONから読み込むための構造体
 * @details
 * サーバーのIPアドレスをソースコードに埋め込むと、変更のたびに再ビルドが必要になります。
 * 実行時に差し替えられる外部設定として切り出すことで、
 * ビルド済みの実行ファイルのまま接続先を変更できるようにしています。
 */
#pragma once
#include <string>
#include <cstdint>

struct NetworkConfig
{
    // 参加人数の上限（スタートグリッドが4つしか無いため、これを超える値は許容しない）
    static constexpr int MAX_SUPPORTED_PLAYERS = 4;

    std::string serverIp = "127.0.0.1";  ///< 接続先サーバーのIPアドレス
    uint16_t    serverPort = 50000;      ///< サーバーのポート番号（TCP/UDP共通）
    int         targetPlayerCount = 4;   ///< マッチングに必要な人数

    /**
     * @brief JSONから設定を読み込む
     * @details
     * ファイルが存在しない・壊れている場合でもデフォルト値で起動を継続します。
     * 設定ミスでゲームが起動しなくなる事態を避けるための方針です。
     * @param path 設定ファイルのパス
     * @return 読み込んだ設定（失敗時はデフォルト値）
     */
    static NetworkConfig LoadOrDefault(const std::string& path);

    /**
     * @brief 現在の設定をJSONファイルへ書き出す
     * @details
     * 設定ファイルが存在しない場合に既定値を書き出す用途で使用します。
     * 「どんな項目が設定できるのか」がファイル自体に現れるため、
     * 手で作らせるよりも設定ミスが起きにくくなります。
     * @param path 書き出し先のパス
     * @return 書き出しに成功したら true
     */
    bool Save(const std::string& path) const;
};