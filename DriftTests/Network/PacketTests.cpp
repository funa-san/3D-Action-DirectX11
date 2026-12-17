/**
 * @file PacketTests.cpp
 * @brief 共有のパケット定義（Shared/NetworkPacket.h・ItemRules.h）のテスト
 * @details 届いたバイト列は信用できない。短い・長さが合わない・途中で切れた文字を含むものでも、落ちずに弾けるかを確かめる
 */
#include "Support/TestHelpers.h"

#include <limits>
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

    TEST_CLASS(CarStateQuantizeTests)
    {
    public:
        TEST_METHOD(RoundTripErrorIsAtMostHalfStep)
        {
            // 丸めの誤差は半目盛りまで。位置なら 0.5（車の長さ 280 の 1/560）で、先読みのずれ（平均 13 前後）よりずっと小さい
            CarStateValues values;
            values.posX = 12345.678f;
            values.posY = 3.21f;
            values.posZ = -14321.4f;
            values.rotX = 1.234f;
            values.rotY = -97.531f;
            values.rotZ = -0.75f;
            values.velX = 57.5f * 1.3f;
            values.velZ = -12.3456f;

            const CarStateValues back = DequantizeCarState(QuantizeCarState(values));

            Assert::AreEqual(values.posX, back.posX, CAR_POSITION_STEP / 2);
            Assert::AreEqual(values.posY, back.posY, CAR_HEIGHT_STEP / 2);
            Assert::AreEqual(values.posZ, back.posZ, CAR_POSITION_STEP / 2);
            Assert::AreEqual(values.rotX, back.rotX, CAR_ANGLE_STEP / 2);
            Assert::AreEqual(values.rotY, back.rotY, CAR_ANGLE_STEP / 2);
            Assert::AreEqual(values.rotZ, back.rotZ, CAR_ANGLE_STEP / 2);
            Assert::AreEqual(values.velX, back.velX, CAR_VELOCITY_STEP / 2);
            Assert::AreEqual(values.velZ, back.velZ, CAR_VELOCITY_STEP / 2);
        }

        TEST_METHOD(FoldsUnwrappedYawIntoHalfTurn)
        {
            // 自車の向きは折り返さない値で、何周もすると 725 度などになる。同じ向きとして -180〜180 に畳む
            Assert::AreEqual(5.0f, DequantizeAngleDeg(QuantizeAngleDeg(725.0f)), CAR_ANGLE_STEP);
            Assert::AreEqual(170.0f, DequantizeAngleDeg(QuantizeAngleDeg(-190.0f)), CAR_ANGLE_STEP);

            // 180 度と -180 度は同じ向き（16bit の端からあふれない）
            Assert::AreEqual(static_cast<int>(QuantizeAngleDeg(-180.0f)), static_cast<int>(QuantizeAngleDeg(180.0f)));
        }

        TEST_METHOD(ClampsOutOfRangeValues)
        {
            // 範囲の外は端に寄る（符号が反転して反対側へ飛ぶことはない）
            Assert::AreEqual(32767.0f, DequantizeFromInt16(QuantizeToInt16(50'000.0f, CAR_POSITION_STEP), CAR_POSITION_STEP));
            Assert::AreEqual(-32767.0f, DequantizeFromInt16(QuantizeToInt16(-50'000.0f, CAR_POSITION_STEP), CAR_POSITION_STEP));
        }

        TEST_METHOD(BrokenNumbersBecomeZero)
        {
            // 整数には NaN が無いので、壊れた値はパケットに乗らない（受け手もサーバーも、いつも有限の値を受け取る）
            const float nan = std::numeric_limits<float>::quiet_NaN();
            const float inf = std::numeric_limits<float>::infinity();

            Assert::AreEqual(0, static_cast<int>(QuantizeToInt16(nan, CAR_POSITION_STEP)));
            Assert::AreEqual(0, static_cast<int>(QuantizeToInt16(-inf, CAR_VELOCITY_STEP)));
            Assert::AreEqual(0, static_cast<int>(QuantizeAngleDeg(inf)));
            Assert::AreEqual(0, static_cast<int>(QuantizeRaceProgress(nan)));
        }

        TEST_METHOD(RaceProgressNeverRoundsUpToFinish)
        {
            // 四捨五入だとゴールの手前を 3周と送り、サーバーが一瞬早く完走と認めてしまう。切り捨てなので届かない
            const float finish = static_cast<float>(RACE_LAP_COUNT);
            Assert::IsTrue(DequantizeRaceProgress(QuantizeRaceProgress(finish - 0.00005f)) < finish);
            Assert::AreEqual(finish, DequantizeRaceProgress(QuantizeRaceProgress(finish)));
        }

        TEST_METHOD(KeepsNegativeProgressBeforeStartLine)
        {
            // スタート直後はゴールラインの手前（負の進行度）にいる
            Assert::AreEqual(-0.02f, DequantizeRaceProgress(QuantizeRaceProgress(-0.02f)), RACE_PROGRESS_STEP);
        }

        TEST_METHOD(FakeVelocityStillLooksImpossible)
        {
            // 偽の速度を端に寄せて小さくしてしまうと、サーバーが「ありえない速さ」と気づけなくなる。最高速の3倍より十分大きく届く
            constexpr float FAKE_VELOCITY_PER_FRAME = 1000.0f;
            const float back = DequantizeFromInt16(QuantizeToInt16(FAKE_VELOCITY_PER_FRAME, CAR_VELOCITY_STEP), CAR_VELOCITY_STEP);
            Assert::IsTrue(back > 57.5f * 3.0f);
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
