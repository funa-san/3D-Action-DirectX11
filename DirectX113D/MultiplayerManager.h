#pragma once
#include "NetworkManager.h"
#include "NetworkCar.h"
#include "TransformData.h"
#include <d3d11.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

// 前方宣言
class CarController;

/**
 * @class MultiplayerManager
 * @brief マルチプレイにおけるネットワーク通信と他プレイヤーの管理を行うシングルトンクラス
 * @details
 * パケットの送受信、他車の生成・更新・描画、および自車と他車間の衝突判定（ノックバック処理）をカプセル化します。
 * GameSceneの肥大化を防ぐため、通信関連の責務を単一化して引き受けます。
 * また、シーン遷移時（ロビー画面 ➔ ゲーム本編 ➔ リザルト画面）に通信が切断されるのを防ぐため、
 * シングルトンパターンを採用してアプリケーション全体で単一のインスタンスを保持します。
 */
class MultiplayerManager
{
private:
    NetworkManager m_networkManager;                               // ネットワーク通信の実体
    std::map<uint8_t, std::unique_ptr<NetworkCar>> m_networkCars;  // IDをキーとした他車のリスト

    uint8_t m_myClientId = 0;                  // 自身のクライアントID
    const uint16_t SERVER_PORT = 50000;        // 接続先ポート
    const std::string SERVER_IP = "127.0.0.1"; // 接続先IPアドレス

    int m_hitCooldown = 0;                     // 多段ヒット防止用タイマー

    /**
     * @brief プライベートコンストラクタ
     * @details シングルトンパターンのため、外部からのインスタンス生成を禁止します。
     */
    MultiplayerManager() = default;

    /**
     * @brief プライベートデストラクタ
     */
    ~MultiplayerManager();

    // シングルトンの鉄則として、コピーコンストラクタと代入演算子を禁止（delete）
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;

public:
    /**
     * @brief MultiplayerManagerの唯一のインスタンスを取得する
     * @return MultiplayerManager& アプリケーション全体で共有される単一のインスタンスへの参照
     */
    static MultiplayerManager& Instance()
    {
        static MultiplayerManager instance;
        return instance;
    }

    /**
     * @brief ネットワークの初期化とクライアントIDの取得
     */
    void Init();

    /**
     * @brief 通信処理と他車の更新、当たり判定を実行する（毎フレーム呼び出し）
     * @param device モデル生成用のD3D11デバイス
     * @param localCar 自車のコントローラーポインタ（速度やノックバック用）
     * @param localOffset 自車の現在座標・回転データ
     * @param baseTransforms 他車を生成する際の初期パーツデータ
     * @param isOnRoad 自車がコース上にいるかどうかのフラグ
     */
    void Update(ID3D11Device* device, CarController* localCar, const TransformData& localOffset, std::map<std::string, TransformData>& baseTransforms, bool isOnRoad);

    /**
     * @brief ネットワーク上の他車を描画する
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /**
     * @brief ネットワークシミュレーターのImGuiを描画する
     */
    void DrawDebugGUI();

    /**
     * @brief 通信リソースの解放
     */
    void Release();
};