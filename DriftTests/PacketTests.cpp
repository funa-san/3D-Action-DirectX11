/**
 * @file PacketTests.cpp
 * @brief 共有のパケット定義（Shared/NetworkPacket.h・ItemRules.h）のテスト
 * @details 届いたバイト列は信用できない。短い・長さが合わない・途中で切れた文字を含むものでも、落ちずに弾けるかを確かめる
 */
#include "TestHelpers.h"

#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace PacketTests
{
    TEST_CLASS(TryParsePacketTests)
    {
    public:
        TEST_METHOD(RejectsBufferShorterThanPacket)
        {
            const PacketPing ping = TestHelpers::MakePingReply(100, 200);
            std::vector<char> bytes(sizeof(ping));
            std::memcpy(bytes.data(), &ping, sizeof(ping));

            PacketPing out{};
            Assert::IsFalse(TryParsePacket(bytes.data(), bytes.size() - 1, out));
            Assert::IsTrue(TryParsePacket(bytes.data(), bytes.size(), out));
            Assert::AreEqual(100u, out.clientTimeMs);
        }

        TEST_METHOD(RejectsNullBuffer)
        {
            PacketHeader out{};
            Assert::IsFalse(TryParsePacket(nullptr, 100, out));
        }
    };

    TEST_CLASS(ServerLogPacketTests)
    {
    public:
        TEST_METHOD(RoundTripsText)
        {
            const std::vector<char> packet = BuildServerLogPacket("[Match] Race started.");
            const std::optional<std::string> text = ParseServerLogPacket(packet.data(), packet.size());

            Assert::IsTrue(text.has_value());
            Assert::AreEqual(std::string("[Match] Race started."), *text);
        }

        TEST_METHOD(TruncatesWithoutSplittingUtf8Character)
        {
            // 上限の1バイト手前から3バイトの文字（あ）が始まる。上限で切ると文字の途中になるので、その文字ごと落とすはず
            std::string longText(MAX_SERVER_LOG_TEXT - 1, 'a');
            longText += "\xE3\x81\x82";

            const std::vector<char> packet = BuildServerLogPacket(longText);
            const std::optional<std::string> text = ParseServerLogPacket(packet.data(), packet.size());

            Assert::IsTrue(text.has_value());
            Assert::AreEqual(MAX_SERVER_LOG_TEXT - 1, text->size());
        }

        TEST_METHOD(RejectsDeclaredSizeThatDoesNotMatch)
        {
            // TCP は packetSize で区切っている。宣言と実際が違うものを読むと、次のパケットの頭を文字として読んでしまう
            std::vector<char> packet = BuildServerLogPacket("hello");
            packet.push_back('!');

            Assert::IsFalse(ParseServerLogPacket(packet.data(), packet.size()).has_value());
        }

        TEST_METHOD(ReplacesControlCharacters)
        {
            // 改行やエスケープ文字でログの表示が崩されないようにする
            const std::vector<char> packet = BuildServerLogPacket("a\nb\x1B" "c");
            const std::optional<std::string> text = ParseServerLogPacket(packet.data(), packet.size());

            Assert::IsTrue(text.has_value());
            Assert::AreEqual(std::string("a?b?c"), *text);
        }
    };

    TEST_CLASS(InputAxisTests)
    {
    public:
        TEST_METHOD(KeyboardValuesRoundTripExactly)
        {
            // キーボードの -1 / 0 / 1 は、送って戻しても同じ値になる（受け手の先読みが送り手と同じ操作で計算できる）
            for (const float value : { -1.0f, 0.0f, 1.0f })
            {
                Assert::AreEqual(value, DecodeInputAxis(EncodeInputAxis(value)));
            }
        }

        TEST_METHOD(ClampsOutOfRangeValues)
        {
            Assert::AreEqual(static_cast<int>(INPUT_AXIS_SCALE), static_cast<int>(EncodeInputAxis(5.0f)));
            Assert::AreEqual(-1.0f, DecodeInputAxis(-128));
        }
    };

    TEST_CLASS(LapGapTests)
    {
    public:
        TEST_METHOD(IgnoresLapCount)
        {
            Assert::AreEqual(0.0f, GetLapGap(2.25f, 0.25f), 1e-5f);
        }

        TEST_METHOD(MeasuresAcrossFinishLine)
        {
            // 0.99 と 0.01 は、1周の割合で 0.02 しか離れていない
            Assert::AreEqual(0.02f, GetLapGap(2.99f, 0.01f), 1e-5f);
        }

        TEST_METHOD(HandlesNegativeProgressBeforeStartLine)
        {
            // スタート直後はゴールラインの手前（負の進行度）にいる
            Assert::AreEqual(0.02f, GetLapGap(-0.02f, 0.0f), 1e-5f);
        }
    };
}
