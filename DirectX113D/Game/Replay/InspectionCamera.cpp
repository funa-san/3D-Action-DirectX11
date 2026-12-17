#include "Game/Replay/InspectionCamera.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Utility/MathUtility.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

void InspectionCamera::CycleMode()
{
    switch (m_mode)
    {
    case Mode::Follow: m_mode = Mode::Side;   break;
    case Mode::Side:   m_mode = Mode::Top;    break;
    case Mode::Top:    m_mode = Mode::Follow; break;
    }
}

void InspectionCamera::Apply(const Subject& subject, float dt, Camera& camera)
{
    using namespace DirectX;

    if (m_mode == Mode::Follow) return;

    // 基準の向き：ドリフト中は車の向きと進む向きがずれるので、進む向きで見る
    // 急に回るとずれが見にくいので、少しずつ寄せる（止めることもできる）
    if (!m_hasHeading)
    {
        m_headingDeg = subject.courseDeg;
        m_hasHeading = true;
    }
    else if (!m_isHeadingLocked)
    {
        const float ratio = 1.0f - std::exp(-dt / HEADING_SMOOTH_SEC);
        m_headingDeg = MathUtility::WrapDegrees(
            m_headingDeg + MathUtility::ShortestAngleDeltaDeg(m_headingDeg, subject.courseDeg) * ratio);
    }

    // 2台を画面に収める量：ゴーストがあれば、見る車からゴーストまでの半分だけ中心をずらし、2台の間の長さに合わせて離れる
    const XMVECTOR position = XMLoadFloat3(&subject.position);
    XMVECTOR targetOffset = XMVectorZero();
    float targetSeparation = 0.0f;
    if (subject.hasGhost)
    {
        const XMVECTOR toGhost = XMVectorSubtract(XMLoadFloat3(&subject.ghostPosition), position);
        targetOffset = XMVectorScale(toGhost, 0.5f);
        targetSeparation = XMVectorGetX(XMVector3Length(toGhost));
    }

    // ゴーストはパケットが届くたびに飛ぶので、収める量はゆっくり寄せる（見る車そのものには、ぴったり付いていく）
    if (!m_hasFraming)
    {
        XMStoreFloat3(&m_framingOffset, targetOffset);
        m_framingSeparation = targetSeparation;
        m_hasFraming = true;
    }
    else
    {
        const float ratio = 1.0f - std::exp(-dt / FRAMING_SMOOTH_SEC);
        XMStoreFloat3(&m_framingOffset, XMVectorLerp(XMLoadFloat3(&m_framingOffset), targetOffset, ratio));
        m_framingSeparation += (targetSeparation - m_framingSeparation) * ratio;
    }

    const XMVECTOR center = XMVectorAdd(position, XMLoadFloat3(&m_framingOffset));

    // ずれが大きい時は、2台が入るまで離れる
    const float distance = m_isAutoFit ? (std::max)(m_distance, m_framingSeparation * 1.5f + FIT_MARGIN) : m_distance;

    // 向き 0 度で +Z が前、そのとき右は +X（車の物理と同じ決まり）
    const float headingRad = XMConvertToRadians(m_headingDeg);
    const XMVECTOR forward = XMVectorSet(std::sin(headingRad), 0.0f, std::cos(headingRad), 0.0f);
    const XMVECTOR right = XMVectorSet(std::cos(headingRad), 0.0f, -std::sin(headingRad), 0.0f);

    XMVECTOR eye;
    XMVECTOR up;
    if (m_mode == Mode::Side)
    {
        // 進む向きの真横から見る（画面の左右が車の前後になり、前後のずれがそのまま見える）
        const float sideSign = m_isOppositeSide ? -1.0f : 1.0f;
        eye = XMVectorAdd(
            XMVectorAdd(center, XMVectorScale(right, distance * sideSign)),
            XMVectorSet(0.0f, m_sideHeight, 0.0f, 0.0f));
        up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    }
    else
    {
        // 真上から見る。真下を見ると「上」が決まらないので、進む向きを画面の上にする
        eye = XMVectorAdd(center, XMVectorSet(0.0f, distance, 0.0f, 0.0f));
        up = forward;
    }

    camera.SetView(XMMatrixLookAtLH(eye, center, up));

    // ライティング（反射など）はカメラの位置を読むので、位置も書いておく
    XMStoreFloat3(&camera.GetEye(), eye);
    XMStoreFloat3(&camera.GetTarget(), center);
}

void InspectionCamera::DrawGUI()
{
    int mode = static_cast<int>(m_mode);
    ImGui::RadioButton("後ろから##InspectionMode", &mode, static_cast<int>(Mode::Follow));
    ImGui::SameLine();
    ImGui::RadioButton("横から##InspectionMode", &mode, static_cast<int>(Mode::Side));
    ImGui::SameLine();
    ImGui::RadioButton("真上から##InspectionMode", &mode, static_cast<int>(Mode::Top));
    m_mode = static_cast<Mode>(mode);

    if (m_mode == Mode::Follow)
    {
        ImGui::TextDisabled("後ろからだと、前後のずれは奥行きに重なって見えにくくなります。横か真上がおすすめです");
        return;
    }

    if (m_mode == Mode::Side)
    {
        ImGui::TextDisabled("画面の左右が車の前後です。届いた位置（薄い車）と予想した位置（濃い車）の前後のずれが見えます");
    }
    else
    {
        ImGui::TextDisabled("画面の上が進む向きです。前後のずれと、横のずれ（ドリフトで外へふくらむ量）が見えます");
    }

    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    ImGui::SliderFloat("距離##Inspection", &m_distance, 300.0f, 4000.0f, "%.0f");
    if (m_mode == Mode::Side)
    {
        ImGui::SliderFloat("高さ##Inspection", &m_sideHeight, 0.0f, 600.0f, "%.0f");
        ImGui::Checkbox("反対側から見る##Inspection", &m_isOppositeSide);
    }
    ImGui::PopItemWidth();

    ImGui::Checkbox("向きを止める##Inspection", &m_isHeadingLocked);
    ImGui::SameLine();
    ImGui::TextDisabled("（カメラが回らず、ずれだけが動いて見えます）");
    ImGui::Checkbox("2台が入るように離れる##Inspection", &m_isAutoFit);
}

void InspectionCamera::ResetHeading()
{
    m_hasHeading = false;
    m_hasFraming = false;
}
