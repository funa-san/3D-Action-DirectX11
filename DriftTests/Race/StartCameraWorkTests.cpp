/**
 * @file StartCameraWorkTests.cpp
 * @brief スタート前のカメラの動き（StartCameraWork）のテスト
 */
#include <CppUnitTest.h>

#include "Game/Race/StartCameraWork.h"

#include <cmath>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace StartCameraWorkTests
{
    /// @brief map.json と同じ並び（前は +X）。4番目の車から見る
    StartCameraWork::Scene MakeScene()
    {
        StartCameraWork::Scene scene;
        scene.carPos = { -4650.0f, 1.0f, -1237.0f };
        scene.carYawDeg = -90.0f;
        scene.hasLeadCar = true;
        scene.leadPos = { -2400.0f, 1.0f, 1280.0f };
        return scene;
    }

    TEST_CLASS(StartCameraWorkTest)
    {
    public:
        TEST_METHOD(ProgressEndsExactlyWhenTheCountdownStarts)
        {
            Assert::AreEqual(0.0f, StartCameraWork::ToProgress(6.0f, 3.0f), 0.001f);
            Assert::AreEqual(0.5f, StartCameraWork::ToProgress(4.5f, 3.0f), 0.001f);
            Assert::AreEqual(1.0f, StartCameraWork::ToProgress(3.0f, 3.0f), 0.001f);
            Assert::AreEqual(0.0f, StartCameraWork::ToProgress(20.0f, 3.0f), 0.001f);
            Assert::AreEqual(1.0f, StartCameraWork::ToProgress(-5.0f, 3.0f), 0.001f);
        }

        TEST_METHOD(FirstCutStopsBesideMyCar)
        {
            const StartCameraWork::Scene scene = MakeScene();
            const StartCameraPose start = StartCameraWork::Evaluate(scene, 0.0f);
            const StartCameraPose end = StartCameraWork::Evaluate(scene, StartCameraWork::CUT_RATIO - 0.0001f);

            Assert::IsTrue(start.target.x > scene.leadPos.x);          // 先頭の車より前から始まる
            Assert::AreEqual(scene.carPos.x, end.target.x, 5.0f);      // 自分の車を見て終わる
            Assert::AreEqual(scene.carPos.z, end.target.z, 5.0f);
            Assert::IsTrue(end.eye.z > scene.carPos.z + 100.0f);       // 左（+Z）側から見る
        }

        TEST_METHOD(SecondCutGoesFromFrontThroughTheRightSide)
        {
            const StartCameraWork::Scene scene = MakeScene();
            const StartCameraPose front = StartCameraWork::Evaluate(scene, StartCameraWork::CUT_RATIO);
            Assert::IsTrue(front.eye.x > scene.carPos.x + 300.0f); // 正面（+X）

            // 回っている間は、ずっと右（-Z）側にいる
            for (float p = StartCameraWork::CUT_RATIO; p < 0.99f; p += 0.01f)
            {
                Assert::IsTrue(StartCameraWork::Evaluate(scene, p).eye.z < scene.carPos.z);
            }
        }

        TEST_METHOD(EndsExactlyAtTheChaseCamera)
        {
            const StartCameraWork::Scene scene = MakeScene();
            const StartCameraPose end = StartCameraWork::Evaluate(scene, 1.0f);
            Assert::AreEqual(scene.carPos.x - scene.chaseDistance, end.eye.x, 0.1f);
            Assert::AreEqual(scene.carPos.z, end.eye.z, 0.1f);
            Assert::AreEqual(scene.carPos.y + scene.chaseHeight, end.eye.y, 0.1f);
            Assert::AreEqual(scene.carPos.y + scene.chaseHeight * scene.chaseLookRatio, end.target.y, 0.1f);
        }

        TEST_METHOD(NeverPassesThroughAParkedCar)
        {
            const float cars[4][2] = { { -2400, 1280 }, { -3150, 299 }, { -3900, -492 }, { -4650, -1237 } };
            for (int me = 0; me < 4; ++me)
            {
                StartCameraWork::Scene scene = MakeScene();
                scene.carPos = { cars[me][0], 1.0f, cars[me][1] };
                scene.hasLeadCar = (me > 0);
                for (int i = 0; i <= 300; ++i)
                {
                    const DirectX::XMFLOAT3 eye = StartCameraWork::Evaluate(scene, i / 300.0f).eye;
                    for (const auto& car : cars)
                    {
                        // 車の箱（前後 140・左右 70）に入らない
                        const bool isInside = std::abs(eye.x - car[0]) < 140.0f && std::abs(eye.z - car[1]) < 70.0f;
                        Assert::IsFalse(isInside);
                    }
                }
            }
        }
    };
}
