#include "Game/RemoteCar/PredictionCompareDemo.h"
#include "Game/Car/CarController.h"
#include "Engine/Input/IInputDevice.h"
#include "Game/Bot/LocalBotManager.h"

#include <cmath>

namespace
{
    /// ずれを「車の何台分か」で出すための車の長さ
    constexpr float CAR_LENGTH = CarController::CAR_HALF_LENGTH * 2.0f;

    /// @brief 時刻 a が b より前か（32bit で一周するので差で比べる）
    bool IsBefore(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) < 0; }
}

void PredictionCompareDemo::HandleInput(const IInputDevice& input, RemoteCarManager& remoteCars)
{
    if (input.GetKeyTrigger(VK_F3))
    {
        m_isEnabled = !m_isEnabled;
        m_samples.clear();
        m_trueCars.clear();
    }
    if (!m_isEnabled) return;

    // 左から、手当てが少ない順に並べる（なし → 直線 → 円弧 → 物理）
    if (input.GetKeyTrigger('1')) SelectMode(remoteCars, RemotePrediction::Mode::None);
    if (input.GetKeyTrigger('2')) SelectMode(remoteCars, RemotePrediction::Mode::Linear);
    if (input.GetKeyTrigger('3')) SelectMode(remoteCars, RemotePrediction::Mode::ArcCourse);
    if (input.GetKeyTrigger('4')) SelectMode(remoteCars, RemotePrediction::Mode::Physics);
}

void PredictionCompareDemo::SelectMode(RemoteCarManager& remoteCars, RemotePrediction::Mode mode)
{
    if (remoteCars.GetPredictionMode() == mode) return;
    remoteCars.SetPredictionMode(mode);
    m_samples.clear();
}

void PredictionCompareDemo::Update(const RemoteCarManager& remoteCars, const LocalBotManager& localBots, uint32_t frameNowMs)
{
    m_trueCars.clear();
    if (!m_isEnabled) return;

    // 描いている車と同じ時刻の本当の位置で比べる（時刻がずれると、その分の距離までずれに入ってしまう）
    const uint32_t displayMs = remoteCars.GetDisplayMs();

    float gapSum = 0.0f;
    int gapCount = 0;
    for (const auto& [id, car] : remoteCars.GetCars())
    {
        // 描いていない車・ゴールした車（すり抜けるのでずれは関係ない）は比べない
        if (car.drive->IsTimeout() || car.drive->IsFinished()) continue;

        const LocalBot* bot = localBots.FindByClientId(id);
        if (!bot) continue;

        const std::optional<BotTruePose> truth = bot->GetTruePoseAt(displayMs);
        if (!truth) continue;

        m_trueCars.push_back({ id, car.drive->MakePoseAt(truth->posX, truth->posY, truth->posZ, truth->yawDeg) });

        gapSum += std::hypot(truth->posX - car.drive->GetPosX(), truth->posZ - car.drive->GetPosZ()) / CAR_LENGTH;
        ++gapCount;
    }

    if (gapCount > 0)
    {
        m_samples.push_back({ frameNowMs, gapSum / static_cast<float>(gapCount) });
    }

    // 平均を取る期間より古いものは捨てる
    while (!m_samples.empty() && IsBefore(m_samples.front().timeMs + AVERAGE_WINDOW_MS, frameNowMs))
    {
        m_samples.pop_front();
    }
}

void PredictionCompareDemo::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj,
    const RemoteCarManager& remoteCars) const
{
    const RemoteCarManager::CarMap& cars = remoteCars.GetCars();
    for (const TrueCar& trueCar : m_trueCars)
    {
        // 見た目はその bot の車を借りる（色が同じなので、どの車の本当の位置かが分かる）
        const auto it = cars.find(trueCar.id);
        if (it == cars.end() || !it->second.model) continue;
        it->second.model->DrawPose(context, view, proj, trueCar.pose, TRUE_CAR_ALPHA);
    }
}

PredictionCompareView PredictionCompareDemo::GetView(RemotePrediction::Mode mode) const
{
    PredictionCompareView result;
    result.isVisible = m_isEnabled;
    result.mode = mode;
    result.hasGap = !m_samples.empty();
    if (result.hasGap)
    {
        float sum = 0.0f;
        for (const GapSample& sample : m_samples) sum += sample.gapCars;
        result.gapCars = sum / static_cast<float>(m_samples.size());
    }
    return result;
}
