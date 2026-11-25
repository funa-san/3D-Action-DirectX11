#include "Game/Replay/ReplayGapMonitor.h"
#include "Game/RemoteCar/RemoteCarDrive.h"
#include "Game/RemoteCar/SnapshotInterpolator.h"
#include "Game/Car/CarController.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
    /// 車の長さ（ずれを「車何台分」で見せるのに使う）
    constexpr float CAR_LENGTH = CarController::CAR_HALF_LENGTH * 2.0f;

    /// これより遅い時は、進む向きではなく車の向きを使う（1/60秒あたり。止まっている時は進む向きが決まらない）
    constexpr float MIN_COURSE_SPEED = 0.5f;
}

ReplayGapMonitor::CarGap ReplayGapMonitor::MeasureRemote(const RemoteCarDrive& drive, const SnapshotInterpolator* interpolator, int interpolationBufferMs)
{
    const TransformData ghost = drive.GetReceivedPose();
    const float courseDeg = ToCourseDeg(drive.GetVelX(), drive.GetVelZ(), drive.GetRotY());
    CarGap gap;
    gap.isLocalCar = false;
    gap.clientId = drive.GetId();
    gap.ageMs = drive.GetLastPacketAgeMs();
    SplitAlongCourse(drive.GetPosX() - ghost.posX, drive.GetPosZ() - ghost.posZ, courseDeg, gap.forward, gap.side);

    // 補間で描いた位置が、予想した位置からどれだけ後ろにあるか（補間は予想しない分、いつも過去になる）
    if (interpolator && interpolator->GetPose())
    {
        const TransformData& pose = *interpolator->GetPose();
        InterpolatedGap interpolated;
        float side = 0.0f;
        SplitAlongCourse(pose.posX - drive.GetPosX(), pose.posZ - drive.GetPosZ(), courseDeg, interpolated.forward, side);
        interpolated.delayMs = interpolator->GetSmoothedAgeMs() + static_cast<float>(interpolationBufferMs);
        interpolated.starvedCount = interpolator->GetStarvedCount();
        gap.interpolated = interpolated;
    }
    return gap;
}

ReplayGapMonitor::CarGap ReplayGapMonitor::MeasureLocal(const ReplayCarFrame& truth, const RemoteCarDrive& seen, uint8_t myClientId)
{
    CarGap gap;
    gap.isLocalCar = true;
    gap.clientId = myClientId;
    gap.ageMs = seen.GetLastPacketAgeMs();
    SplitAlongCourse(seen.GetPosX() - truth.posX, seen.GetPosZ() - truth.posZ,
        ToCourseDeg(truth.velX, truth.velZ, truth.rotY), gap.forward, gap.side);
    return gap;
}

float ReplayGapMonitor::ToCourseDeg(float velX, float velZ, float yawDeg)
{
    if (std::hypot(velX, velZ) < MIN_COURSE_SPEED) return yawDeg;

    // 向き 0 度で +Z（車の物理と同じ決まり）
    return DirectX::XMConvertToDegrees(std::atan2(velX, velZ));
}

void ReplayGapMonitor::Record(const std::optional<CarGap>& gap)
{
    m_history[m_historyOffset] = gap ? gap->forward : 0.0f;
    m_historyOffset = (m_historyOffset + 1) % HISTORY_SIZE;
}

void ReplayGapMonitor::Clear()
{
    m_history.fill(0.0f);
    m_historyOffset = 0;
}

void ReplayGapMonitor::Draw(const std::optional<CarGap>& gap) const
{
    if (!gap)
    {
        ImGui::TextDisabled("自車を見ると「本当の位置と、相手の画面に映っていた位置」、他車を見ると「届いた位置と、予想した位置」のずれが出ます（Tab / X で切り替え）");
        return;
    }

    if (gap->isLocalCar)
    {
        // 相手の画面での自車が、本当の自車からどれだけずれて見えていたか（相手が見ていた、回線のせいのずれ）
        ImGui::Text("自車（ID %d）　相手の画面でのずれ：前後 %+.0f（車 %+.2f 台分）　横 %+.0f　／　届いた時の遅れ %u ms",
            static_cast<int>(gap->clientId), gap->forward, gap->forward / CAR_LENGTH, gap->side, gap->ageMs);
    }
    else
    {
        // 予想で前へ進めた距離が、遅れを取り戻した量（速さ × 遅れ）になっているかを見る
        ImGui::Text("ID %d　予想で進めた距離：前へ %.0f（車 %.2f 台分）　横へ %+.0f　／　届いた時の遅れ %u ms",
            static_cast<int>(gap->clientId), gap->forward, gap->forward / CAR_LENGTH, gap->side, gap->ageMs);

        // 補間で描いた場合は、予想した位置よりどれだけ後ろか（＝デッドレコニングで取り戻している量）
        if (gap->interpolated)
        {
            ImGui::Text("補間で描くと：予想した位置より %+.0f（車 %+.2f 台分）　／　補間の遅れ %.0f ms　止まって待った回数 %d",
                gap->interpolated->forward, gap->interpolated->forward / CAR_LENGTH,
                gap->interpolated->delayMs, gap->interpolated->starvedCount);
        }
    }

    // グラフの高さは、車1台分か、履歴の最大の大きい方にそろえる（小さいずれも見えるように）
    float maxGap = CAR_LENGTH;
    for (const float value : m_history)
    {
        maxGap = (std::max)(maxGap, std::abs(value));
    }

    char overlay[64];
    snprintf(overlay, sizeof(overlay), "前後のずれ（直近5秒、上端 %.0f）", maxGap);

    // 下のパネルの残りの高さいっぱいに描く（狭い時も、つぶれないよう最低限の高さは取る）
    constexpr float MIN_GRAPH_HEIGHT = 40.0f;
    const float graphHeight = (std::max)(ImGui::GetContentRegionAvail().y, MIN_GRAPH_HEIGHT);
    ImGui::PlotLines("##CarGap", m_history.data(), HISTORY_SIZE, m_historyOffset,
        overlay, -maxGap, maxGap, ImVec2(-1.0f, graphHeight));
}

void ReplayGapMonitor::SplitAlongCourse(float dx, float dz, float courseDeg, float& forward, float& side)
{
    const float courseRad = DirectX::XMConvertToRadians(courseDeg);
    forward = dx * std::sin(courseRad) + dz * std::cos(courseRad);
    side = dx * std::cos(courseRad) - dz * std::sin(courseRad);
}