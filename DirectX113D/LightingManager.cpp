#include "LightingManager.h"
#include <random>

#include <algorithm>
#include <imgui.h>
#include <cmath>

using namespace DirectX;

namespace
{
    // 昼と夜のプリセット
    // 実際の天球運動を計算するより、2つの「見た目」を直接補間する方が
    // 演出として狙った絵を作りやすいため、この方式を採用している
    const XMFLOAT3 DAY_SUN_DIR = { 0.45f,  0.80f, -0.40f };
    const XMFLOAT3 NIGHT_SUN_DIR = { -0.35f,  0.65f,  0.60f }; // 月光は逆方向から当てる

    const XMFLOAT3 DAY_SUN_COLOR = { 1.00f, 0.96f, 0.88f };  // わずかに暖色
    const XMFLOAT3 NIGHT_SUN_COLOR = { 0.35f, 0.45f, 0.75f };  // 青い月光

    const float DAY_SUN_INTENSITY = 0.90f;
    const float NIGHT_SUN_INTENSITY = 0.30f;

    const XMFLOAT3 DAY_SKY_COLOR = { 0.38f, 0.48f, 0.62f };  // 上からの空の色
    const XMFLOAT3 NIGHT_SKY_COLOR = { 0.06f, 0.08f, 0.16f };

    const XMFLOAT3 DAY_GROUND_COLOR = { 0.30f, 0.28f, 0.24f };  // 地面からの照り返し
    const XMFLOAT3 NIGHT_GROUND_COLOR = { 0.04f, 0.04f, 0.06f };

    XMFLOAT3 Lerp3(const XMFLOAT3& a, const XMFLOAT3& b, float t)
    {
        XMFLOAT3 result;
        XMStoreFloat3(&result, XMVectorLerp(XMLoadFloat3(&a), XMLoadFloat3(&b), t));
        return result;
    }

    XMFLOAT3 Scale3(const XMFLOAT3& v, float s)
    {
        return { v.x * s, v.y * s, v.z * s };
    }

    XMFLOAT3 Normalize3(const XMFLOAT3& v)
    {
        XMFLOAT3 result;
        XMStoreFloat3(&result, XMVector3Normalize(XMLoadFloat3(&v)));
        return result;
    }
}

bool LightingManager::Init(ID3D11Device* device)
{
    if (!device) return false;

    // 多重初期化を避ける（シーンを跨いでも生き続けるシングルトンのため）
    if (m_pConstantBuffer) return true;

    D3D11_BUFFER_DESC desc = {};
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.ByteWidth = sizeof(LightBufferData);
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

    if (FAILED(device->CreateBuffer(&desc, nullptr, m_pConstantBuffer.GetAddressOf())))
    {
        return false;
    }

    UpdateFromTimeOfDay();
    return true;
}

void LightingManager::UpdateFromTimeOfDay()
{
    const float t = m_settings.timeOfDay;

    m_data.sunDir = Normalize3(Lerp3(DAY_SUN_DIR, NIGHT_SUN_DIR, t));
    m_data.timeOfDay = t;

    m_data.sunColor = Lerp3(DAY_SUN_COLOR, NIGHT_SUN_COLOR, t);
    m_data.sunIntensity = std::lerp(DAY_SUN_INTENSITY, NIGHT_SUN_INTENSITY, t) * m_settings.sunIntensityScale;

    m_data.skyColor = Scale3(Lerp3(DAY_SKY_COLOR, NIGHT_SKY_COLOR, t), m_settings.ambientScale);
    m_data.groundColor = Scale3(Lerp3(DAY_GROUND_COLOR, NIGHT_GROUND_COLOR, t), m_settings.ambientScale);

    m_data.specularStrength = m_settings.specularStrength;
}

void LightingManager::Apply(ID3D11DeviceContext* context)
{
    if (!context || !m_pConstantBuffer) return;

    UpdateFromTimeOfDay();

    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &m_data, 0, 0);

    // ピクセルシェーダーのスロット b1 に供給する
    // ここを呼ばないと PixelShader.hlsl の LightBuffer が未定義のままになる
    ID3D11Buffer* pCB = m_pConstantBuffer.Get();
    context->PSSetConstantBuffers(1, 1, &pCB);
}

void LightingManager::DrawDebugGUI()
{
    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    ImGui::SliderFloat("時間帯（0:昼 〜 1:夜）", &m_settings.timeOfDay, 0.0f, 1.0f);
    ImGui::SliderFloat("太陽の強さ", &m_settings.sunIntensityScale, 0.0f, 2.0f);
    ImGui::SliderFloat("環境光の強さ", &m_settings.ambientScale, 0.0f, 2.0f);
    ImGui::SliderFloat("ハイライトの強さ", &m_settings.specularStrength, 0.0f, 1.0f);

    // 空の太陽は、上の光と同じ向きに出る
    ImGui::SeparatorText("空");
    ImGui::Checkbox("式で空を描く（大気散乱）", &m_settings.useAtmosphereSky);
    if (m_settings.useAtmosphereSky)
    {
        ImGui::SliderFloat("空の明るさ", &m_settings.skyBrightness, 0.3f, 3.0f);
        ImGui::SliderFloat("もやの濃さ", &m_settings.skyHaze, 0.0f, 4.0f);

        ImGui::SeparatorText("雲");
        ImGui::Checkbox("雲を出す", &m_settings.cloudsEnabled);
        if (m_settings.cloudsEnabled)
        {
            ImGui::SliderFloat("雲の量", &m_settings.cloudCoverage, 0.0f, 1.0f);
            ImGui::SliderFloat("雲の大きさ (km)", &m_settings.cloudSizeKm, 1.0f, 8.0f);
            ImGui::SliderFloat("雲の濃さ", &m_settings.cloudDensity, 10.0f, 150.0f);
            ImGui::SliderFloat("流れる速さ (km/秒)", &m_settings.cloudWindSpeed, 0.0f, 0.2f, "%.3f");

            // 模様を大きくずらすだけで、別の形の雲になる
            if (ImGui::Button("別の雲にする"))
            {
                static std::mt19937 random{ std::random_device{}() };
                m_settings.cloudSeed = std::uniform_real_distribution<float>(0.0f, 256.0f)(random);
            }
        }
    }
    else
    {
        ImGui::TextDisabled("写真の空を表示中（比べる用）");
    }

    ImGui::PopItemWidth();

    ImGui::Spacing();
    ImGui::Text("太陽の向き: %.2f, %.2f, %.2f", m_data.sunDir.x, m_data.sunDir.y, m_data.sunDir.z);
    ImGui::ColorButton("太陽の色", ImVec4(m_data.sunColor.x, m_data.sunColor.y, m_data.sunColor.z, 1.0f));
    ImGui::SameLine();
    ImGui::TextUnformatted("太陽の色");
    ImGui::ColorButton("空からの光", ImVec4(m_data.skyColor.x, m_data.skyColor.y, m_data.skyColor.z, 1.0f));
    ImGui::SameLine();
    ImGui::TextUnformatted("空からの光（上を向いた面）");
    ImGui::ColorButton("地面からの照り返し", ImVec4(m_data.groundColor.x, m_data.groundColor.y, m_data.groundColor.z, 1.0f));
    ImGui::SameLine();
    ImGui::TextUnformatted("地面からの照り返し（下を向いた面）");
}