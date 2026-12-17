/**
 * @file ReliableChannelTests.cpp
 * @brief RUDP の部品（Shared/ReliableChannel.h）と、そのデータグラムの読み書きのテスト
 * @details
 * 部品はソケットも時計も持たないので、2つの部品の間に「遅れて届く・落ちる」線をテストの中で作って試す。
 * 最後の比較は、同じロス・同じ送り直しの規則のまま「順番どおりに渡す（TCP の考え方）」と「届いたら渡す（RUDP）」だけを変えた模型
 */
#include "Support/TestHelpers.h"
#include "ReliableChannel.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <random>
#include <sstream>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace ReliableChannelTests
{
    using Outgoing = ReliableChannel::Outgoing;

    /// @brief 知らせの中身（番号で見分けるだけ）
    std::vector<char> MakeMessage(uint32_t id)
    {
        std::vector<char> bytes(sizeof(id));
        std::memcpy(bytes.data(), &id, sizeof(id));
        return bytes;
    }

    uint32_t ReadMessageId(const Outgoing& datagram)
    {
        uint32_t id = 0;
        std::memcpy(&id, datagram.payload.data(), sizeof(id));
        return id;
    }

    /// @brief 届いたデータグラムを部品に渡す
    bool Receive(ReliableChannel& channel, const Outgoing& datagram, uint32_t nowMs)
    {
        return channel.OnReceive(datagram.hasMessage, datagram.sequence, datagram.hasAck, datagram.ack, datagram.ackBits, nowMs);
    }

    /// @brief 片道の線（決まった遅れで届き、決まった割合で落ちる。乱数の種を決めているので毎回同じ結果になる）
    class LossyLine
    {
    public:
        LossyLine(uint32_t delayMs, double lossRate, uint32_t seed) : m_delayMs(delayMs), m_lossRate(lossRate), m_random(seed) {}

        void Send(const std::vector<Outgoing>& datagrams, uint32_t nowMs)
        {
            std::uniform_real_distribution<double> dice(0.0, 1.0);
            for (const Outgoing& datagram : datagrams)
            {
                if (dice(m_random) < m_lossRate) continue;
                m_onWire.push_back({ nowMs + m_delayMs, datagram });
            }
        }

        /// @brief 届く時刻になったものを取り出す
        std::vector<Outgoing> TakeArrived(uint32_t nowMs)
        {
            std::vector<Outgoing> arrived;
            for (auto it = m_onWire.begin(); it != m_onWire.end();)
            {
                if (static_cast<int32_t>(nowMs - it->arriveMs) >= 0)
                {
                    arrived.push_back(it->datagram);
                    it = m_onWire.erase(it);
                }
                else
                {
                    ++it;
                }
            }
            return arrived;
        }

    private:
        struct OnWire { uint32_t arriveMs; Outgoing datagram; };
        uint32_t m_delayMs;
        double m_lossRate;
        std::mt19937 m_random;
        std::vector<OnWire> m_onWire;
    };

    /// @brief 「届いたら渡す（RUDP）」と「順番を待つ（TCP の考え方）」の比較結果
    struct OrderComparison
    {
        double unorderedAvgMs = 0.0; ///< 届いたら渡す：送ってから渡すまでの平均
        uint32_t unorderedP95Ms = 0;
        uint32_t unorderedMaxMs = 0;
        double orderedAvgMs = 0.0;   ///< 順番を待つ：同じく平均
        uint32_t orderedP95Ms = 0;
        uint32_t orderedMaxMs = 0;
        uint32_t blockedCount = 0;   ///< 順番を待ったせいで遅れた知らせ（自分は落ちていないのに、前のものに待たされた）
        uint64_t resends = 0;        ///< 送り直した回数
    };

    constexpr uint32_t COMPARE_MESSAGE_COUNT = 300;

    /**
     * @brief 同じ線・同じ送り直しの規則のまま、受け手が順番を待つか待たないかだけを変えて、送ってから渡すまでの時間を比べる
     * @param oneWayMs 片道の遅れ
     * @param lossRate 行きも帰りも、この割合で落ちる
     * @param intervalMs 知らせを送る間隔
     * @param seed 乱数の種（同じなら毎回同じ結果）
     */
    OrderComparison CompareWithOrdered(uint32_t oneWayMs, double lossRate, uint32_t intervalMs, uint32_t seed)
    {
        ReliableChannel a;
        ReliableChannel b;
        LossyLine aToB(oneWayMs, lossRate, seed);
        LossyLine bToA(oneWayMs, lossRate, seed + 1);
        std::vector<Outgoing> out;

        std::vector<uint32_t> sentMs(COMPARE_MESSAGE_COUNT, 0);
        std::vector<uint32_t> arrivedMs(COMPARE_MESSAGE_COUNT, UINT32_MAX);
        uint32_t queued = 0;
        const uint32_t endMs = COMPARE_MESSAGE_COUNT * intervalMs + 30000; // 最後の知らせを送ってから、送り直しが終わるまで十分に待つ

        for (uint32_t now = 0; now < endMs; ++now)
        {
            if (queued < COMPARE_MESSAGE_COUNT && now % intervalMs == 0)
            {
                sentMs[queued] = now;
                const std::vector<char> message = MakeMessage(queued++);
                a.Queue(message.data(), message.size());
            }

            for (const Outgoing& datagram : aToB.TakeArrived(now))
            {
                if (Receive(b, datagram, now)) arrivedMs[ReadMessageId(datagram)] = now;
            }
            for (const Outgoing& datagram : bToA.TakeArrived(now))
            {
                Receive(a, datagram, now);
            }

            a.CollectOutgoing(now, out);
            aToB.Send(out, now);
            b.CollectOutgoing(now, out);
            bToA.Send(out, now);
        }

        // 順番を待つ場合：その知らせより前のものが全部そろうまで渡せない
        std::vector<uint32_t> unordered, ordered;
        uint32_t allArrivedMs = 0;
        OrderComparison result;
        for (uint32_t i = 0; i < COMPARE_MESSAGE_COUNT; ++i)
        {
            Assert::AreNotEqual(UINT32_MAX, arrivedMs[i], L"すべて届く");
            allArrivedMs = (std::max)(allArrivedMs, arrivedMs[i]);
            unordered.push_back(arrivedMs[i] - sentMs[i]);
            ordered.push_back(allArrivedMs - sentMs[i]);
            if (ordered.back() > unordered.back()) ++result.blockedCount;
        }

        auto summarize = [](std::vector<uint32_t> values, double& avg, uint32_t& p95, uint32_t& max)
            {
                double total = 0.0;
                for (uint32_t v : values) total += v;
                avg = total / static_cast<double>(values.size());
                std::sort(values.begin(), values.end());
                p95 = values[(std::min)(values.size() - 1, values.size() * 95 / 100)];
                max = values.back();
            };
        summarize(unordered, result.unorderedAvgMs, result.unorderedP95Ms, result.unorderedMaxMs);
        summarize(ordered, result.orderedAvgMs, result.orderedP95Ms, result.orderedMaxMs);
        result.resends = a.GetStats().resends;
        return result;
    }

    TEST_CLASS(BasicTests)
    {
    public:
        TEST_METHOD(DeliversOnceAndStopsResendingAfterAck)
        {
            ReliableChannel sender;
            ReliableChannel receiver;
            std::vector<Outgoing> out;

            const std::vector<char> message = MakeMessage(7);
            sender.Queue(message.data(), message.size());
            sender.CollectOutgoing(1000, out);
            Assert::AreEqual(size_t(1), out.size());
            Assert::IsTrue(out[0].hasMessage);
            Assert::IsFalse(out[0].hasAck, L"まだ何も受け取っていないので、確認は付けない");

            Assert::IsTrue(Receive(receiver, out[0], 1050));
            Assert::AreEqual(7u, ReadMessageId(out[0]));

            // 受け手は、送るものが無くても確認だけを返す
            std::vector<Outgoing> acks;
            receiver.CollectOutgoing(1050, acks);
            Assert::AreEqual(size_t(1), acks.size());
            Assert::IsFalse(acks[0].hasMessage);
            Assert::IsTrue(acks[0].hasAck);

            Assert::IsFalse(Receive(sender, acks[0], 1100));
            Assert::AreEqual(size_t(0), sender.GetInFlightCount());

            // 確認が来たので、時間がたっても送り直さない
            sender.CollectOutgoing(5000, out);
            Assert::AreEqual(size_t(0), out.size());
            Assert::AreEqual(100u, sender.GetStats().lastAckMs);
        }

        TEST_METHOD(ResendsOnlyAfterTheInterval)
        {
            ReliableChannel sender;
            std::vector<Outgoing> out;
            const std::vector<char> message = MakeMessage(1);
            sender.Queue(message.data(), message.size());

            sender.CollectOutgoing(1000, out); // 落ちたことにする
            const uint32_t interval = sender.GetResendIntervalMs();

            sender.CollectOutgoing(1000 + interval - 1, out);
            Assert::AreEqual(size_t(0), out.size(), L"間隔より前には送り直さない");

            sender.CollectOutgoing(1000 + interval, out);
            Assert::AreEqual(size_t(1), out.size());
            Assert::AreEqual(1ull, static_cast<unsigned long long>(sender.GetStats().resends));
        }

        TEST_METHOD(DuplicateIsDeliveredOnlyOnce)
        {
            ReliableChannel sender;
            ReliableChannel receiver;
            std::vector<Outgoing> out;
            const std::vector<char> message = MakeMessage(3);
            sender.Queue(message.data(), message.size());
            sender.CollectOutgoing(0, out);

            Assert::IsTrue(Receive(receiver, out[0], 10));
            Assert::IsFalse(Receive(receiver, out[0], 20), L"同じ番号の2回目は渡さない");

            // 重複でも確認は返す（前の確認が落ちたので、送り直してきている）
            std::vector<Outgoing> acks;
            receiver.CollectOutgoing(20, acks);
            Assert::AreEqual(size_t(1), acks.size());
            Assert::AreEqual(1ull, static_cast<unsigned long long>(receiver.GetStats().duplicates));
        }

        TEST_METHOD(LaterMessageIsNotBlockedByLostEarlierOne)
        {
            ReliableChannel sender;
            ReliableChannel receiver;
            std::vector<Outgoing> out;
            for (uint32_t id = 1; id <= 3; ++id)
            {
                const std::vector<char> message = MakeMessage(id);
                sender.Queue(message.data(), message.size());
            }
            sender.CollectOutgoing(0, out);
            Assert::AreEqual(size_t(3), out.size());

            // 1つ目が落ちても、2つ目と3つ目は届いた瞬間に渡せる（TCP なら1つ目の送り直しを待つ）
            Assert::IsTrue(Receive(receiver, out[1], 50));
            Assert::IsTrue(Receive(receiver, out[2], 50));

            // 確認には2つ目と3つ目だけが入り、1つ目だけが送り直しに残る
            std::vector<Outgoing> acks;
            receiver.CollectOutgoing(50, acks);
            Receive(sender, acks[0], 100);
            Assert::AreEqual(size_t(1), sender.GetInFlightCount());

            sender.CollectOutgoing(100 + sender.GetResendIntervalMs(), out);
            Assert::AreEqual(size_t(1), out.size());
            Assert::AreEqual(1u, ReadMessageId(out[0]));
            Assert::IsTrue(Receive(receiver, out[0], 300), L"遅れて届いた1つ目も、まだ渡していないので渡す");
        }

        TEST_METHOD(WindowLimitsMessagesWaitingForAck)
        {
            ReliableChannel sender;
            std::vector<Outgoing> out;
            for (uint32_t id = 0; id < 40; ++id)
            {
                const std::vector<char> message = MakeMessage(id);
                sender.Queue(message.data(), message.size());
            }

            sender.CollectOutgoing(0, out);
            Assert::AreEqual(size_t(ReliableChannel::WINDOW), out.size(), L"確認を待てるのは WINDOW 個まで");
            Assert::AreEqual(size_t(40 - ReliableChannel::WINDOW), sender.GetWaitingCount());
        }

        TEST_METHOD(AckBeforeReceivingAnythingIsNotMistakenForSequenceZero)
        {
            ReliableChannel sender;  // 番号 0 から付ける
            ReliableChannel receiver;
            std::vector<Outgoing> out;
            const std::vector<char> message = MakeMessage(0);
            sender.Queue(message.data(), message.size());
            sender.CollectOutgoing(0, out);

            // 受け手から、何も受け取っていない状態のデータグラム（ack = 0）が届いても、0 番が届いたとは思わない
            const std::vector<char> other = MakeMessage(99);
            receiver.Queue(other.data(), other.size());
            std::vector<Outgoing> fromReceiver;
            receiver.CollectOutgoing(0, fromReceiver);
            Assert::IsFalse(fromReceiver[0].hasAck);

            Receive(sender, fromReceiver[0], 10);
            Assert::AreEqual(size_t(1), sender.GetInFlightCount());
        }

        TEST_METHOD(SequenceWrapsAround)
        {
            // 65534 から始めて、一周をまたぐ
            ReliableChannel sender(65534);
            ReliableChannel receiver;
            std::vector<Outgoing> out;
            for (uint32_t id = 0; id < 4; ++id)
            {
                const std::vector<char> message = MakeMessage(id);
                sender.Queue(message.data(), message.size());
            }
            sender.CollectOutgoing(0, out);
            Assert::AreEqual(uint16_t(65534), out[0].sequence);
            Assert::AreEqual(uint16_t(1), out[3].sequence);

            // 0 番（一周した後）が先に届き、65535 番が後から届いても、どちらも1回だけ渡す
            Assert::IsTrue(Receive(receiver, out[2], 10));
            Assert::IsTrue(Receive(receiver, out[0], 10));
            Assert::IsTrue(Receive(receiver, out[1], 10));
            Assert::IsTrue(Receive(receiver, out[3], 10));
            Assert::IsFalse(Receive(receiver, out[1], 20));

            std::vector<Outgoing> acks;
            receiver.CollectOutgoing(20, acks);
            Receive(sender, acks[0], 30);
            Assert::AreEqual(size_t(0), sender.GetInFlightCount());
        }

        TEST_METHOD(RttFollowsMeasuredRoundTrips)
        {
            ReliableChannel sender;
            ReliableChannel receiver;
            std::vector<Outgoing> out;
            std::vector<Outgoing> acks;

            // 往復 200ms を何度も測ると、往復時間が 200ms に寄り、送り直しの間隔も伸びる
            uint32_t now = 0;
            for (uint32_t id = 0; id < 60; ++id)
            {
                const std::vector<char> message = MakeMessage(id);
                sender.Queue(message.data(), message.size());
                sender.CollectOutgoing(now, out);
                Receive(receiver, out[0], now + 100);
                receiver.CollectOutgoing(now + 100, acks);
                Receive(sender, acks[0], now + 200);
                now += 300;
            }
            Assert::AreEqual(200.0f, sender.GetRttMs(), 5.0f);
            Assert::AreEqual(300.0f, static_cast<float>(sender.GetResendIntervalMs()), 2.0f);
        }
    };

    TEST_CLASS(LossyLineTests)
    {
    public:
        TEST_METHOD(EveryMessageArrivesExactlyOnceUnderHeavyLoss)
        {
            // 行き帰りとも 30% 落ちる・片道 60ms の線で、200個の知らせを 20ms おきに送る
            ReliableChannel a;
            ReliableChannel b;
            LossyLine aToB(60, 0.3, 11);
            LossyLine bToA(60, 0.3, 12);
            std::map<uint32_t, int> deliveredCount;
            std::vector<Outgoing> out;

            constexpr uint32_t MESSAGE_COUNT = 200;
            uint32_t queued = 0;
            for (uint32_t now = 0; now < 30000; ++now)
            {
                if (queued < MESSAGE_COUNT && now % 20 == 0)
                {
                    const std::vector<char> message = MakeMessage(queued++);
                    a.Queue(message.data(), message.size());
                }

                for (const Outgoing& datagram : aToB.TakeArrived(now))
                {
                    if (Receive(b, datagram, now)) ++deliveredCount[ReadMessageId(datagram)];
                }
                for (const Outgoing& datagram : bToA.TakeArrived(now))
                {
                    Receive(a, datagram, now);
                }

                a.CollectOutgoing(now, out);
                aToB.Send(out, now);
                b.CollectOutgoing(now, out);
                bToA.Send(out, now);
            }

            Assert::AreEqual(size_t(MESSAGE_COUNT), deliveredCount.size(), L"すべて届く");
            for (const auto& [id, count] : deliveredCount)
            {
                Assert::AreEqual(1, count, L"どれも1回だけ渡す");
            }
            Assert::AreEqual(size_t(0), a.GetInFlightCount(), L"すべて確認が取れている");
            Assert::IsTrue(a.GetStats().resends > 0, L"落ちた分は送り直している");
        }

        TEST_METHOD(CompareWithWaitingForOrder)
        {
            // 片道 50ms・ロス 5%・知らせは 100ms おき（アイテムの知らせくらいの頻度）
            const OrderComparison r = CompareWithOrdered(50, 0.05, 100, 21);

            char text[256];
            std::snprintf(text, sizeof(text),
                "片道50ms・ロス5%%・%u個: 届いたら渡す 平均%.1fms 最大%ums / 順番を待つ 平均%.1fms 最大%ums（前の知らせに待たされた: %u個）\n",
                COMPARE_MESSAGE_COUNT, r.unorderedAvgMs, r.unorderedMaxMs, r.orderedAvgMs, r.orderedMaxMs, r.blockedCount);
            Logger::WriteMessage(text);

            Assert::IsTrue(r.unorderedAvgMs <= r.orderedAvgMs);
            Assert::IsTrue(r.blockedCount > 0, L"順番を待つと、落ちていない知らせまで待たされることがある");
        }

        TEST_METHOD(SweepLossAndWriteCsv)
        {
            // ロス率と遅れと知らせの間隔を変えて同じ比較をし、ReliableSweep.csv に書く（資料のグラフ用）。
            // 送り直しの規則は両方とも RUDP のもの（RTT×1.5、最小 50ms）。本物の TCP は送り直しの待ちが最小 200ms（Linux）〜300ms（Windows）と長いので、
            // ここでの「順番を待つ」は TCP より有利な模型。本物の TCP との比較は DriftBot と netem で取る（RUDP_DESIGN.md）
            constexpr uint32_t ONE_WAY_MS[] = { 25, 50, 100 };
            constexpr double LOSS_RATES[] = { 0.0, 0.01, 0.02, 0.05, 0.10, 0.20 };
            constexpr uint32_t INTERVALS_MS[] = { 100, 500 };

            const std::filesystem::path path = std::filesystem::absolute("ReliableSweep.csv");
            std::ofstream csv(path);
            Assert::IsTrue(csv.is_open(), L"ReliableSweep.csv を書けない");
            csv << "one_way_ms,loss_pct,interval_ms,messages,unordered_avg_ms,unordered_p95_ms,unordered_max_ms,"
                   "ordered_avg_ms,ordered_p95_ms,ordered_max_ms,blocked,resends\n";
            csv << std::fixed << std::setprecision(1);

            std::ostringstream log;
            log << std::fixed << std::setprecision(1);
            log << "片道 / ロス% / 間隔 : 届いたら渡す 平均・p95 / 順番を待つ 平均・p95 / 待たされた数\n";

            uint32_t seed = 100;
            for (const uint32_t oneWayMs : ONE_WAY_MS)
            {
                for (const double loss : LOSS_RATES)
                {
                    for (const uint32_t intervalMs : INTERVALS_MS)
                    {
                        const OrderComparison r = CompareWithOrdered(oneWayMs, loss, intervalMs, seed);
                        seed += 2;

                        csv << oneWayMs << ',' << loss * 100.0 << ',' << intervalMs << ',' << COMPARE_MESSAGE_COUNT << ','
                            << r.unorderedAvgMs << ',' << r.unorderedP95Ms << ',' << r.unorderedMaxMs << ','
                            << r.orderedAvgMs << ',' << r.orderedP95Ms << ',' << r.orderedMaxMs << ','
                            << r.blockedCount << ',' << r.resends << '\n';
                        log << oneWayMs << "ms / " << loss * 100.0 << "% / " << intervalMs << "ms : "
                            << r.unorderedAvgMs << "・" << r.unorderedP95Ms << " / "
                            << r.orderedAvgMs << "・" << r.orderedP95Ms << " / " << r.blockedCount << '\n';

                        // 届いたら渡す方が、順番を待つ方より遅くなることはない
                        Assert::IsTrue(r.unorderedAvgMs <= r.orderedAvgMs);
                        Assert::IsTrue(r.unorderedP95Ms <= r.orderedP95Ms);
                        // ロスが無ければ、待たされる知らせも無い
                        if (loss == 0.0) Assert::AreEqual(0u, r.blockedCount, L"ロスなしなら順番待ちは起きない");
                    }
                }
            }
            csv.close();

            Logger::WriteMessage(log.str().c_str());
            Logger::WriteMessage(("CSV: " + path.string() + "\n").c_str());
        }
    };

    TEST_CLASS(ReliablePacketTests)
    {
    public:
        TEST_METHOD(BuildAndParseRoundTrip)
        {
            const PacketFinishReport inner = { MakeHeader<PacketFinishReport>(PacketType::FinishReport, 2), 12345 };
            PacketReliable head{};
            head.sequence = 10;
            head.ack = 9;
            head.ackBits = 0x5;
            head.flags = RELIABLE_HAS_MESSAGE | RELIABLE_HAS_ACK;
            const std::vector<char> bytes = BuildReliablePacket(2, head, reinterpret_cast<const char*>(&inner), sizeof(inner));

            PacketReliable parsed{};
            size_t offset = 0, payloadSize = 0;
            Assert::IsTrue(ParseReliablePacket(bytes.data(), bytes.size(), parsed, offset, payloadSize));
            Assert::AreEqual(uint16_t(10), parsed.sequence);
            Assert::AreEqual(sizeof(inner), payloadSize);

            PacketFinishReport readBack{};
            Assert::IsTrue(TryParsePacket(bytes.data() + offset, payloadSize, readBack));
            Assert::AreEqual(12345u, readBack.raceTimeMs);
        }

        TEST_METHOD(RejectsBrokenDatagrams)
        {
            const PacketFinishReport inner = { MakeHeader<PacketFinishReport>(PacketType::FinishReport, 2), 1 };
            PacketReliable head{};
            head.flags = RELIABLE_HAS_MESSAGE;
            std::vector<char> bytes = BuildReliablePacket(2, head, reinterpret_cast<const char*>(&inner), sizeof(inner));

            PacketReliable parsed{};
            size_t offset = 0, payloadSize = 0;

            // 長さが合わない
            Assert::IsFalse(ParseReliablePacket(bytes.data(), bytes.size() - 1, parsed, offset, payloadSize));

            // 知らせがあると言っているのに、中身が無い
            const std::vector<char> empty = BuildReliablePacket(2, head, nullptr, 0);
            Assert::IsFalse(ParseReliablePacket(empty.data(), empty.size(), parsed, offset, payloadSize));

            // 中の知らせの長さが合わない
            PacketFinishReport wrongInner = inner;
            wrongInner.header.packetSize = 99;
            const std::vector<char> wrong = BuildReliablePacket(2, head, reinterpret_cast<const char*>(&wrongInner), sizeof(wrongInner));
            Assert::IsFalse(ParseReliablePacket(wrong.data(), wrong.size(), parsed, offset, payloadSize));

            // 大きすぎる
            std::vector<char> big(MAX_RELIABLE_PAYLOAD + 1, 0);
            PacketHeader bigHeader = { PacketType::FinishReport, 2, static_cast<uint16_t>(big.size()) };
            std::memcpy(big.data(), &bigHeader, sizeof(bigHeader));
            const std::vector<char> tooBig = BuildReliablePacket(2, head, big.data(), big.size());
            Assert::IsFalse(ParseReliablePacket(tooBig.data(), tooBig.size(), parsed, offset, payloadSize));
        }
    };
}
