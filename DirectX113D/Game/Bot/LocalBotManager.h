/**
 * @file LocalBotManager.h
 * @brief ゲームの中で走る bot をまとめて持つ
 * @details
 * PC1台で、自分を含めて最大4人のレースを見せるためのもの。
 * bot は自分のいる部屋に、本物のクライアントと同じ通信で入る。サーバーは bot と人を区別しない。
 * コースはレースの画面が読み込んだものを、値だけ写して受け取る（SetCourse）
 *
 * 持ち主と渡し方
 * - シーン（ロビー・レース）をまたいで生きるので、持ち主はシーンより長く生きる Application（メンバーとして持つ）
 * - Application のループから毎フレーム Update を呼ぶ
 * - シーンへは SceneServices で渡し、シーンはその下の部品（ロビーの UI・先読みの見比べ・開発用の画面）へ引数で渡す
 *
 * 以前はシングルトンだった。bot はレースに出る「ゲームの中身」で、2つあっても壊れない（Singleton にする理由が無い）。
 * どこからでも Instance() で呼べると、どの部品が bot を使うのかがコードから見えないので、持ち主から渡す形に直した
 */
#pragma once
#include "Game/Bot/BotCourseLine.h"
#include "Game/Bot/LocalBot.h"
#include "NetworkPacket.h"

#include <array>
#include <memory>
#include <optional>
#include <vector>

class StageManager;
class ILobbyNetwork;

class LocalBotManager
{
public:
    static constexpr int MAX_BOTS = 3; ///< 自分を入れて1部屋の定員（4人）まで

    LocalBotManager() = default;

    // bot の接続を持つので、コピーで同じ bot が2つにならないようにする
    LocalBotManager(const LocalBotManager&) = delete;
    LocalBotManager& operator=(const LocalBotManager&) = delete;

    /**
     * @brief 自分のいる部屋を調べるのに使う、ロビーの通信の窓口を受け取る（Application の初期化で1回呼ぶ）
     * @details 渡されるまでは、bot を足せない（部屋にいるかが分からないため）
     */
    void SetLobbyNetwork(const ILobbyNetwork* network) { m_network = network; }

    /// @brief 毎フレーム呼ぶ（自分が部屋を出たら、bot も外す）
    void Update();

    /**
     * @brief レースの画面が読み込んだコースを写す（GameScene の初期化で、読み込みの完了を伝える前に呼ぶ）
     * @details bot は、これが届くまでスタート位置に並ばず、読み込みの完了も伝えない
     */
    void SetCourse(const StageManager& stage);

    /// @brief bot を足せるか（自分が部屋にいて、レース前で、部屋に空きがある）
    bool CanAddBot() const;

    /// @brief bot を1台足す（自分のいる部屋に入る）
    void AddBot();

    /// @brief bot をすべて外す
    void RemoveAll();

    /// @brief bot の数
    int GetBotCount() const { return static_cast<int>(m_bots.size()); }

    /**
     * @brief サーバーが決めた ID から bot を探す（ロビーで、その人が bot か・どんな回線にしているかを出す）
     * @return 見つからなければ nullptr（自分や、ほかの PC の人）
     */
    const LocalBot* FindByClientId(uint8_t clientId) const;

    /// @brief 画面に出す番号（BOT 1 の 1）から bot を探す（bot の視点のウィンドウが、どの bot を映すかを覚えておくのに使う）
    const LocalBot* FindByNumber(int number) const;

    /// @brief 足した順に i 番目の bot（範囲の外なら nullptr）
    const LocalBot* GetBotAt(int index) const
    {
        return (index >= 0 && index < GetBotCount()) ? m_bots[static_cast<size_t>(index)].get() : nullptr;
    }

    // ---- 見る・聞く bot（音の同期の確認と、bot の視点のウィンドウが同じ bot を指す） ----

    /// @brief 選んでいる bot（いなければ nullptr）
    const LocalBot* GetTarget() const;

    /// @brief 次の bot を選ぶ（最後の次は最初に戻る）
    void SelectNextTarget();

    /// @brief 選んでいる bot の設定を変える（音の同期の確認の画面から、遅延を変える）
    void SetTargetSettings(const LocalBotSettings& settings);

    /**
     * @brief 音の同期の確認を始める・やめる
     * @details 始めると、選んでいる bot はその場で決まったリズムで音を出し、ほかの bot は静かに止まる。
     *          レースの画面を抜ける時は、必ずやめること（bot はシーンをまたいで残るため）
     */
    void SetSoundCheck(bool isEnabled) { m_isSoundCheck = isEnabled; }

    /// @brief bot の追加と、bot ごとの悪い回線の設定を出す（ロビーとレースの右のパネルから呼ぶ）
    void DrawDebugGUI();

private:
    const ILobbyNetwork* m_network = nullptr; ///< 自分のいる部屋を調べる窓口（Application が渡す）
    std::vector<std::unique_ptr<LocalBot>> m_bots;

    /// @brief 自分がオンラインでどこかの部屋にいるか
    bool IsMeInRoom() const;
    std::optional<BotCourseLine> m_course; ///< レースの画面が渡したコース（同じマップなので、次のレースでも使える）
    uint8_t m_roomId = NO_ROOM;            ///< bot を入れた部屋（自分がこの部屋を出たら、bot も外す）
    int m_nextNumber = 1;                  ///< 次に足す bot の番号
    size_t m_targetIndex = 0;              ///< 見る・聞く bot（m_bots の番号。bot が減って範囲を外れたら最初の bot）
    bool m_isSoundCheck = false;           ///< 音の同期を確かめているか

    /// @brief 何台目に足すかで変える、最初の設定（良い回線・普通・悪い回線の3台が並ぶように）
    static LocalBotSettings DefaultSettings(int slot);

    /// @brief bot 1台分の設定と様子を出す
    /// @return 「外す」が押されたら true
    static bool DrawBot(LocalBot& bot);
};
