/**
 * @file NetworkMonitorPanel.h
 * @brief 通信モニター（ゲーム画面の下に、ネットワークの数字をひと目で並べる）
 * @details
 * 回線（RTT・時計・通信量）／自車の送信（回数・相手の画面での外れ）／他車（届いた時の遅れ・距離）／
 * アイテム（取れた数・確定までの時間）／再現中の悪い回線 の5列。
 * 値を読むだけで、何も変えない（設定は右の Inspector で変える）。良い・注意・悪いを緑・黄・赤で出す
 */
#pragma once

struct TransformData;
class MultiplayerManager;
class RemoteCarManager;

class NetworkMonitorPanel
{
public:
    /**
     * @brief 中身を描く（EditorPanels::DrawBottomPanel の中で呼ぶ）
     * @param network 通信の窓口
     * @param remoteCars 他車（無ければ nullptr）
     * @param localTransform 自車の位置（他車までの距離に使う。無ければ nullptr）
     */
    void Draw(const MultiplayerManager& network, const RemoteCarManager* remoteCars, const TransformData* localTransform) const;

private:
    void DrawConnectionColumn(const MultiplayerManager& network) const; ///< 回線（RTT・時計・通信量）
    void DrawSendColumn(const MultiplayerManager& network) const;       ///< 自車の送信（回数・相手の画面での外れ）

    /// @brief 他車（届いた時の遅れ・距離・状態）と、捨てたパケットの数
    void DrawRemoteCarsColumn(const MultiplayerManager& network, const RemoteCarManager* remoteCars, const TransformData* localTransform) const;

    void DrawItemColumn(const MultiplayerManager& network) const;       ///< アイテム（取れた数・触れてから確定までの時間）
    void DrawSimulationColumn(const MultiplayerManager& network) const; ///< 再現中の悪い回線（数字を見る時の条件）
};