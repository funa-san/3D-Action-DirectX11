/**
 * @file MatchRoom.h
 * @brief 1部屋分の参加者と試合の進行を管理する
 * @details ホスト・準備・入室可否・開始・着順をサーバーだけで決め、クライアント間の食い違いをなくす
 */
#pragma once
#include <cstdint>
#include <vector>
#include "Packet.h"

 /// @brief 試合の進行段階
enum class MatchPhase : uint8_t
{
    Lobby,  ///< 入室・準備を受け付け中
    InRace, ///< レース中（入室不可）
};

class MatchRoom
{
public:
    static constexpr size_t MAX_MEMBERS = 4;                ///< 定員
    static constexpr size_t MIN_MEMBERS_TO_START = 1;       ///< 開始に必要な人数
    static constexpr uint64_t LOAD_TIMEOUT_MS = 8000;       ///< 読み込み待ちの上限（切断判定の10秒より短く）
    static constexpr uint64_t RACE_START_DELAY_MS = 6000;   ///< カウントダウン開始からGOまで（導入3秒 + 3,2,1 の3秒）
    static constexpr uint64_t FINISH_WINDOW_MS = 30000;     ///< 1位のゴールから結果を出すまでの上限
    static constexpr uint64_t ALL_FINISHED_DELAY_MS = 3000; ///< 全員ゴールしてから結果を出すまで（ゴール演出の時間）
    static constexpr uint64_t MAX_REPORT_DELAY_MS = 15000;  ///< ゴールから報告が届くまでに許す遅れ

    /// @brief 参加者1人分の状態
    struct Member
    {
        uint8_t id = 0;
        bool isReady = false;      ///< 準備完了
        bool isInLobby = true;     ///< ロビー画面にいる
        bool isLoaded = false;     ///< レース画面の読み込み完了
        bool hasFinished = false;  ///< ゴールした
        uint32_t finishTimeMs = 0; ///< ゴールタイム
        float raceProgress = 0.0f; ///< 最後に届いた進行度（未完走の順位付けに使う）
    };

    /**
     * @brief 入室できるか判定する
     * @param outReason できない場合の理由
     * @return 入室できるなら true
     */
    bool CanJoin(JoinRejectReason& outReason) const;

    /// @brief 参加者を末尾に追加する
    void AddMember(uint8_t id);

    /// @brief 参加者を取り除く
    void RemoveMember(uint8_t id);

    /**
     * @brief 準備状態を更新する
     * @return ロビーにいる人なら true
     */
    bool SetReady(uint8_t id, bool isReady);

    /**
     * @brief 開始要求を判定し、条件を満たせばレースを始める
     * @param requesterId 要求した人のID
     * @param nowMs 現在時刻
     * @return 開始したら true
     */
    bool TryStartRace(uint8_t requesterId, uint64_t nowMs);

    /// @brief 読み込み完了を記録する
    void MarkLoaded(uint8_t id);

    /**
     * @brief カウントダウンを始めるか判定する（全員の読み込み完了、または待ち時間切れ）
     * @return 今回始めるなら true（1レースに1回だけ）
     */
    bool TryBeginCountdown(uint64_t nowMs);

    /// @brief 全員が読み込み完了しているか
    bool IsEveryoneLoaded() const;

    /// @brief GOのサーバー時刻
    uint64_t GetGoTimeMs() const { return m_goTimeMs; }

    /**
     * @brief 最新の進行度を記録する
     * @param id プレイヤーのID
     * @param raceProgress スタートからの進行度
     */
    void UpdateProgress(uint8_t id, float raceProgress);

    /**
     * @brief ゴールの報告を受け付ける
     * @param id 報告した人のID
     * @param reportedMs 報告されたゴールタイム
     * @param nowMs 現在時刻
     * @return 受け付けたら true
     */
    bool ReportFinish(uint8_t id, uint32_t reportedMs, uint64_t nowMs);

    /**
     * @brief 結果を出すタイミングなら着順を確定する（1レースに1回だけ）
     * @param nowMs 現在時刻
     * @param outResult 確定した着順（ヘッダー以外を書き込む）
     * @return 今回確定したら true
     */
    bool TryBuildResult(uint64_t nowMs, PacketRaceResult& outResult);

    /// @brief リザルトからロビーへ戻ったことを記録する
    void ReturnToLobby(uint8_t id);

    MatchPhase GetPhase() const { return m_phase; }                     ///< 現在の段階
    const std::vector<Member>& GetMembers() const { return m_members; } ///< 入室順の参加者（先頭がホスト）

private:
    std::vector<Member> m_members;
    MatchPhase m_phase = MatchPhase::Lobby;
    uint64_t m_raceStartedMs = 0;      ///< 開始を決めた時刻
    uint64_t m_goTimeMs = 0;           ///< GOのサーバー時刻
    bool m_isCountdownStarted = false; ///< カウントダウンを送ったか
    bool m_hasFinisher = false;        ///< 誰かがゴールしたか
    uint64_t m_finishWindowEndMs = 0;  ///< 結果を出す期限
    uint64_t m_allFinishedMs = 0;      ///< 全員がゴールした時刻（0は未達）
    bool m_isResultSent = false;       ///< 結果を出したか

    Member* FindMember(uint8_t id);   ///< IDから参加者を探す
    bool IsEveryoneFinished() const;  ///< 全員ゴールしたか
    void UpdatePhase();               ///< 全員がロビーにいればロビー段階へ戻す
};

static_assert(MatchRoom::MAX_MEMBERS == static_cast<size_t>(MAX_RESULT_ENTRIES), "Result must fit the room size.");