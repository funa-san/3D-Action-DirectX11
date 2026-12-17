/**
 * @file ReliableChannel.h
 * @brief UDP の上で、落とせない知らせを確実に届ける部品（RUDP。相手1人ぶん）
 * @details
 * TCP は全部を1本の列で順番どおりに渡すので、1つ落ちると送り直しが届くまで後ろも全部待たされる。
 * アイテムの結果のように、お互いに順番が関係ない知らせは、落ちたものだけを送り直し、ほかは届いた瞬間に渡したい。
 *
 * - 送り手：知らせに番号を付けて送り、確認が来るまで送り直す（間隔は往復時間から決める）
 * - 受け手：届いたらすぐ渡し、番号で重複を捨てる。受け取ったことは「一番新しい番号＋その前の32個のビット」で返す
 * - 確認を待つ知らせは WINDOW 個まで。それより多い時は番号を付けずに待たせる（ビットの範囲から外れて確認できなくなるのを防ぐ）
 * - 送り直しの間隔は、何回落ちても伸ばさない（TCP のような指数バックオフはしない）。
 *   バックオフは回線の混雑を和らげる仕組みだが、運ぶのは数十バイトの知らせが時々なので、混雑の原因にならない。
 *   伸ばすと、まとめて落ちた（バースト）後の立ち直りが遅れ、アイテムの結果が遅れて見える。
 *   相手がいなくなった時に送り続けることもない（切断は生存確認で分かり、その時に記録ごと捨てる）
 *
 * ソケットも時計も持たない。時刻は引数で受け取り、送るものは CollectOutgoing で取り出す。
 * こうすると、ロス・順序の入れ替わり・番号の一周をテストの中で作れる。
 * クライアントとサーバーの両方が使うので、ヘッダーだけで完結させる
 */
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

/**
 * @brief 番号 a が b より新しいか（16bit で一周するので、差を符号付きにして比べる）
 * @details 65535 の次の 0 は 65535 より新しい。半周（32768）より離れた番号どうしは比べられない
 */
inline bool IsReliableSequenceNewer(uint16_t a, uint16_t b)
{
    return static_cast<int16_t>(static_cast<uint16_t>(a - b)) > 0;
}

/// @brief 送り手・受け手の記録（通信モニターと比較の計測に使う）
struct ReliableChannelStats
{
    uint64_t messagesQueued = 0;   ///< 預かった知らせ
    uint64_t firstSends = 0;       ///< 初めて送った回数
    uint64_t resends = 0;          ///< 送り直した回数
    uint64_t acked = 0;            ///< 相手に届いたと分かった知らせ
    uint64_t ackOnlySends = 0;     ///< 確認だけのデータグラムを送った回数
    uint64_t delivered = 0;        ///< 受け取って渡した知らせ（重複は数えない）
    uint64_t duplicates = 0;       ///< 受け取ったが、もう渡していたので捨てた知らせ
    uint32_t lastAckMs = 0;        ///< 最後に届いたと分かった知らせの、初めて送ってから確認が来るまでの時間
    uint32_t maxAckMs = 0;         ///< その最大
    uint64_t totalAckMs = 0;       ///< 平均を出すための合計
};

class ReliableChannel
{
public:
    static constexpr int WINDOW = 32;               ///< 確認を待てる知らせの数（受け取った印のビットの数と同じ）
    static constexpr uint32_t INITIAL_RTT_MS = 100; ///< 往復時間をまだ測れていない時の見込み
    static constexpr uint32_t MIN_RESEND_MS = 50;   ///< 送り直しの間隔の下限（短すぎると、確認が来る前に何度も送ってしまう）
    static constexpr uint32_t MAX_RESEND_MS = 500;  ///< 送り直しの間隔の上限（長すぎると、落ちた時に待たされる）
    static constexpr float RESEND_RTT_SCALE = 1.5f; ///< 往復時間の何倍待ってから送り直すか（揺れの分の余裕）
    static constexpr float RTT_SMOOTHING = 0.125f;  ///< 往復時間をなめらかにする割合（TCP の SRTT と同じ値）

    /// @brief 送る1データグラムぶん（ヘッダーに入れる値と、中身）
    struct Outgoing
    {
        bool hasMessage = false;   ///< 知らせが入っているか（false なら確認だけ）
        uint16_t sequence = 0;     ///< 知らせの番号（hasMessage の時だけ意味がある）
        bool hasAck = false;       ///< 確認が入っているか（相手から1つも受け取っていなければ false）
        uint16_t ack = 0;          ///< 受け取った一番新しい番号
        uint32_t ackBits = 0;      ///< ack の1つ前から32個を受け取ったか（ビット i が ack - 1 - i）
        std::vector<char> payload; ///< 知らせの中身（ヘッダーから始まるパケット1つ）
    };

    /**
     * @param firstSequence 最初に付ける番号（テストで、番号が一周するところを作るため。ふだんは 0）
     */
    explicit ReliableChannel(uint16_t firstSequence = 0) : m_nextSequence(firstSequence) {}

    /// @brief 送り待ち・確認待ち・受け取りの記録をすべて捨てる（入室し直した時など）
    void Reset(uint16_t firstSequence = 0)
    {
        *this = ReliableChannel(firstSequence);
    }

    /**
     * @brief 知らせを預ける（次の CollectOutgoing で送る）
     * @param data 知らせ（ヘッダーから始まるパケット1つ）
     * @param size その大きさ
     */
    void Queue(const void* data, size_t size)
    {
        const char* bytes = static_cast<const char*>(data);
        m_waiting.emplace_back(bytes, bytes + size);
        ++m_stats.messagesQueued;
    }

    /**
     * @brief 今送るデータグラムを取り出す（初めて送るもの・送り直すもの・確認だけ）
     * @details 毎フレーム（サーバーは毎ティック）呼ぶ。どのデータグラムにも、受け取った印を載せる
     * @param nowMs 今の時刻
     * @param out 送るもの（中身を入れ替える）
     */
    void CollectOutgoing(uint32_t nowMs, std::vector<Outgoing>& out)
    {
        out.clear();

        // 窓に空きがあれば、待たせていた知らせに番号を付ける
        while (!m_waiting.empty() && CanAssignSequence())
        {
            InFlight message;
            message.sequence = m_nextSequence++;
            message.payload = std::move(m_waiting.front());
            m_waiting.pop_front();
            m_inFlight.push_back(std::move(message));
        }

        // まだ送っていないもの・送り直す時間になったものを送る
        const uint32_t resendMs = GetResendIntervalMs();
        for (InFlight& message : m_inFlight)
        {
            const bool isFirst = (message.sendCount == 0);
            if (!isFirst && static_cast<int32_t>(nowMs - message.lastSentMs) < static_cast<int32_t>(resendMs)) continue;

            Outgoing datagram = MakeOutgoingHeader();
            datagram.hasMessage = true;
            datagram.sequence = message.sequence;
            datagram.payload = message.payload;
            out.push_back(std::move(datagram));

            if (isFirst)
            {
                message.firstSentMs = nowMs;
                ++m_stats.firstSends;
            }
            else
            {
                ++m_stats.resends;
            }
            message.lastSentMs = nowMs;
            ++message.sendCount;
        }

        // 送る知らせが無くても、受け取った印は返す（返さないと、相手が送り直し続ける）
        if (out.empty() && m_isAckPending)
        {
            out.push_back(MakeOutgoingHeader());
            ++m_stats.ackOnlySends;
        }

        // 何か送れば、それに受け取った印が載っている
        if (!out.empty()) m_isAckPending = false;
    }

    /**
     * @brief 届いたデータグラムを処理する（相手の確認を読み、知らせが新しければ渡してよいと返す）
     * @param hasMessage 知らせが入っているか
     * @param sequence 知らせの番号
     * @param hasAck 確認が入っているか
     * @param ack 相手が受け取った一番新しい番号
     * @param ackBits その前の32個を受け取ったか
     * @param nowMs 今の時刻（往復時間を測るのに使う）
     * @return 初めて届いた知らせなら true（中身をゲームに渡す）。重複・確認だけなら false
     */
    bool OnReceive(bool hasMessage, uint16_t sequence, bool hasAck, uint16_t ack, uint32_t ackBits, uint32_t nowMs)
    {
        if (hasAck) ApplyAck(ack, ackBits, nowMs);
        if (!hasMessage) return false;

        // 重複でも印は返す（前に返した印が落ちたので、相手が送り直してきている）
        m_isAckPending = true;

        const bool isNew = MarkReceived(sequence);
        if (isNew) ++m_stats.delivered;
        else ++m_stats.duplicates;
        return isNew;
    }

    /// @brief 送り直すまで待つ時間（往復時間の 1.5 倍を 50〜500ms に収める）
    uint32_t GetResendIntervalMs() const
    {
        const float intervalMs = m_rttMs * RESEND_RTT_SCALE;
        return static_cast<uint32_t>(std::clamp(intervalMs, static_cast<float>(MIN_RESEND_MS), static_cast<float>(MAX_RESEND_MS)));
    }

    float GetRttMs() const { return m_rttMs; }                                     ///< なめらかにした往復時間
    size_t GetInFlightCount() const { return m_inFlight.size(); }                  ///< 確認を待っている知らせ
    size_t GetWaitingCount() const { return m_waiting.size(); }                    ///< 窓に空きが無く、番号を付けずに待たせている知らせ
    const ReliableChannelStats& GetStats() const { return m_stats; }               ///< 記録

private:
    /// @brief 送ったが、まだ確認が来ていない知らせ
    struct InFlight
    {
        uint16_t sequence = 0;
        std::vector<char> payload;
        uint32_t firstSentMs = 0;
        uint32_t lastSentMs = 0;
        int sendCount = 0; ///< 送った回数（0 ならまだ送っていない）
    };

    // ---- 送り手 ----
    std::deque<std::vector<char>> m_waiting; ///< 番号を付ける前の知らせ（預けた順）
    std::deque<InFlight> m_inFlight;         ///< 確認待ちの知らせ（番号順）
    uint16_t m_nextSequence = 0;
    float m_rttMs = static_cast<float>(INITIAL_RTT_MS);

    // ---- 受け手 ----
    bool m_hasReceived = false;     ///< 1つでも受け取ったか（それまでは確認を返さない。0 番を受け取ったと誤解させないため）
    uint16_t m_latestReceived = 0;  ///< 受け取った一番新しい番号
    uint32_t m_receivedBits = 0;    ///< その前の32個を受け取ったか（ビット i が m_latestReceived - 1 - i）
    bool m_isAckPending = false;    ///< まだ返していない受け取った印があるか

    ReliableChannelStats m_stats;

    /// @brief 次の番号を付けてよいか（確認待ちの一番古い番号から WINDOW 個まで）
    bool CanAssignSequence() const
    {
        if (m_inFlight.empty()) return true;
        const uint16_t span = static_cast<uint16_t>(m_nextSequence - m_inFlight.front().sequence);
        return span < WINDOW;
    }

    /// @brief 受け取った印だけを入れたデータグラム
    Outgoing MakeOutgoingHeader() const
    {
        Outgoing datagram;
        datagram.hasAck = m_hasReceived;
        datagram.ack = m_latestReceived;
        datagram.ackBits = m_receivedBits;
        return datagram;
    }

    /// @brief 相手の確認で、届いた知らせを確認待ちから外す
    void ApplyAck(uint16_t ack, uint32_t ackBits, uint32_t nowMs)
    {
        for (auto it = m_inFlight.begin(); it != m_inFlight.end();)
        {
            if (it->sendCount > 0 && IsAcked(it->sequence, ack, ackBits))
            {
                const uint32_t ackMs = static_cast<uint32_t>((std::max)(static_cast<int32_t>(nowMs - it->firstSentMs), 0));
                ++m_stats.acked;
                m_stats.lastAckMs = ackMs;
                m_stats.maxAckMs = (std::max)(m_stats.maxAckMs, ackMs);
                m_stats.totalAckMs += ackMs;

                // 1回しか送っていないものだけで往復時間を測る（送り直したものは、どちらへの確認か分からない）
                if (it->sendCount == 1)
                {
                    m_rttMs += (static_cast<float>(ackMs) - m_rttMs) * RTT_SMOOTHING;
                }
                it = m_inFlight.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    /// @brief 番号 sequence が、確認（ack と ackBits）に含まれているか
    static bool IsAcked(uint16_t sequence, uint16_t ack, uint32_t ackBits)
    {
        if (sequence == ack) return true;
        if (!IsReliableSequenceNewer(ack, sequence)) return false;

        const uint16_t distance = static_cast<uint16_t>(ack - sequence); // 1〜
        return distance <= 32 && ((ackBits >> (distance - 1)) & 1u) != 0;
    }

    /**
     * @brief 受け取った印を付ける
     * @return 初めて受け取った番号なら true
     */
    bool MarkReceived(uint16_t sequence)
    {
        if (!m_hasReceived)
        {
            m_hasReceived = true;
            m_latestReceived = sequence;
            m_receivedBits = 0;
            return true;
        }

        if (sequence == m_latestReceived) return false;

        if (IsReliableSequenceNewer(sequence, m_latestReceived))
        {
            // 一番新しい番号が進んだ分だけ、印をずらす（前の一番新しい番号も印に入る）
            const uint16_t shift = static_cast<uint16_t>(sequence - m_latestReceived);
            m_receivedBits = (shift >= 32) ? 0u : (m_receivedBits << shift);
            if (shift <= 32) m_receivedBits |= 1u << (shift - 1);
            m_latestReceived = sequence;
            return true;
        }

        // 古い番号：印の範囲の外なら、もう受け取っている（送り手は WINDOW 個より先へ進まないので、範囲の外の新しい知らせは来ない）
        const uint16_t distance = static_cast<uint16_t>(m_latestReceived - sequence);
        if (distance > 32) return false;

        const uint32_t bit = 1u << (distance - 1);
        if ((m_receivedBits & bit) != 0) return false;
        m_receivedBits |= bit;
        return true;
    }
};
