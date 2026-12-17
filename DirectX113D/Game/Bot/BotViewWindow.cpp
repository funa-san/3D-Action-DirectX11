#include "Game/Bot/BotViewWindow.h"
#include "Engine/Graphics/Effect/PostProcess.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/ScreenLayout.h"
#include "Engine/Graphics/Sprite/SpriteManager.h"
#include "Game/Car/CarSoundMix.h"

#include <d3d11_1.h>
#include <string>

BotViewWindow::BotViewWindow(int botNumber)
    : m_camera(ScreenLayout::VIRTUAL_WIDTH, ScreenLayout::VIRTUAL_HEIGHT)
    , m_botNumber(botNumber)
{
    m_camera.SetFollowTarget(&m_followPoint);
}

bool BotViewWindow::Open(ID3D11Device* device, HWND owner, int tileIndex)
{
    return m_scene.Init(device, static_cast<UINT>(ScreenLayout::VIRTUAL_WIDTH), static_cast<UINT>(ScreenLayout::VIRTUAL_HEIGHT), 4)
        && m_window.Create(device, owner, WINDOW_WIDTH, WINDOW_HEIGHT, tileIndex);
}

void BotViewWindow::BeginRace(ID3D11Device* device, ISoundPlayer& sound, const Camera& playerCamera)
{
    m_camera.GetDistance() = playerCamera.GetDistance();
    m_camera.GetHeight() = playerCamera.GetHeight();
    m_camera.GetTuning() = playerCamera.GetTuning();

    // 走り出した時にカメラを真後ろへ移すよう、見えていない状態から始める
    m_pose.reset();
    m_hud = BotHudInfo{};

    m_ui = std::make_unique<GameSceneUI>();
    m_ui->Init(device, sound);
}

void BotViewWindow::ShowWaiting(const LocalBot* bot, float dt)
{
    m_pose.reset();
    m_hud = BotHudInfo{};
    m_showLamps = false;
    m_isAccel = false;
    m_isDrift = false;
    m_brakeLamp.Update(dt, false);

    // レースの外では UI を出さない（次のレースで作り直す）
    m_ui.reset();

    const std::wstring name = L"BOT " + std::to_wstring(m_botNumber);
    m_window.SetTitle(name + (bot ? L" の視点（部屋で待っています）" : L" の視点（この bot はもういません）"));
}

bool BotViewWindow::ConsumeRendered()
{
    const bool wasRendered = m_isRendered;
    m_isRendered = false;
    return wasRendered;
}

void BotViewWindow::Update(const LocalBot* bot, uint32_t displayMs, float dt, bool showLamps)
{
    const bool wasVisible = m_pose.has_value();
    m_pose = bot ? bot->GetTruePoseAt(displayMs) : std::nullopt;
    m_hud = bot ? bot->GetHudInfo() : BotHudInfo{};
    m_showLamps = showLamps;
    m_isAccel = false;
    m_isDrift = false;
    if (bot && bot->IsInRoom()) m_botClientId = bot->GetClientId();

    const std::wstring name = L"BOT " + std::to_wstring(m_botNumber);
    if (!m_pose)
    {
        m_brakeLamp.Update(dt, false);
        m_window.SetTitle(name + (bot ? L" の視点（走り出すのを待っています）" : L" の視点（この bot はもういません）"));
        return;
    }

    // ブレーキランプは、届いた操作ではなく本当の操作で光らせる（この bot は本当の位置に描くので、光もそろえる）
    bool isHandbrake = false;
    if (const std::optional<BotTrueDrive> drive = bot->GetTrueDriveAt(displayMs); drive && drive->isRacing)
    {
        m_isAccel = CarSoundMix::IsAccelPressed(drive->input);
        m_isDrift = CarSoundMix::IsDrifting(drive->forwardSpeed, drive->input);
        isHandbrake = drive->input.handbrake;
    }
    m_brakeLamp.Update(dt, isHandbrake);
    m_window.SetTitle(name + (showLamps
        ? L" の視点（音を出している bot。下のランプ：橙 = アクセル、水色 = ドリフト）"
        : L" の視点"));

    m_followPoint.SetPos(m_pose->posX, m_pose->posY, m_pose->posZ);
    m_followPoint.SetRot(0.0f, DirectX::XMConvertToRadians(m_pose->yawDeg), 0.0f);

    // 走り出した時は、スタートの前の所から飛んでいかないように、すぐ後ろへ移す
    if (!wasVisible) m_camera.EndScripted();

    // ダッシュ中のカメラの寄り方も、自分の画面と同じにする
    m_camera.SetBoosting(m_hud.isBoosting);
    m_camera.SetSpinning(m_hud.isSpinning);
    m_camera.Update(dt);
}

void BotViewWindow::Render(ID3D11DeviceContext* context, const DrawWorld& drawWorld, const DrawHud& drawHud)
{
    m_isRendered = true;
    ID3D11RenderTargetView* target = m_window.BeginFrame(context);
    if (!target) return;

    static constexpr float BLACK[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    context->ClearRenderTargetView(target, BLACK);

    PostProcess* postProcess = PostProcessAccess::Get();
    if (m_pose && postProcess && drawWorld)
    {
        m_scene.Begin(context, BLACK);

        // 前の描画（ImGui など）が残した設定を既定に戻す（Application::GameLoop と同じ）
        context->OMSetDepthStencilState(nullptr, 0);
        context->RSSetState(nullptr);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);

        // 視点が違うので、光源のバッファも作り直す（自分の画面のぶんは、次のフレームの更新で戻る）
        LightingManager::Instance().SetCameraPos(m_camera.GetEye());
        LightingManager::Instance().Apply(context);

        drawWorld(m_camera.GetView(), m_camera.GetProj());
        m_scene.Resolve(context);

        // 速さとダッシュの演出（ブラーや加速線）は bot の値で掛ける。
        // 値はフレームの始めに 0 に戻るので、自分の画面の値は次のフレームでシーンが入れ直す
        postProcess->BeginFrame();
        if (m_hud.maxSpeed > 0.0f && m_hud.forwardSpeed > 0.0f) postProcess->SetSpeed(m_hud.forwardSpeed / m_hud.maxSpeed);
        postProcess->SetBoost(m_camera.GetBoostBlend());
        postProcess->Apply(context, m_scene.GetSRV(), target, ScreenLayout::Calculate(m_window.GetWidth(), m_window.GetHeight()));
    }

    // UI は bot が並ぶ前（読み込み中）でも出す（カウントダウンの数字など）
    RenderHud(context, target, drawHud);
    if (m_pose && m_showLamps) DrawLamps(context, target);
    m_window.Present();
}

void BotViewWindow::RenderHud(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const DrawHud& drawHud)
{
    if (!drawHud || !m_ui) return;

    // このウィンドウいっぱいに描く（2D の座標は 1280x720 のまま。黒帯の分はずらして縮める）
    context->OMSetRenderTargets(1, &target, nullptr);
    D3D11_VIEWPORT viewport = {};
    viewport.Width = static_cast<float>(m_window.GetWidth());
    viewport.Height = static_cast<float>(m_window.GetHeight());
    viewport.MaxDepth = 1.0f;
    context->RSSetViewports(1, &viewport);

    // 2D の描き先の大きさを、このウィンドウに替えて描き、終わったら自分の画面の大きさに戻す
    SpriteManager& sprites = SpriteManager::Instance();
    const ScreenLayout mainLayout = sprites.GetScreenLayout();
    sprites.SetScreenLayout(ScreenLayout::Calculate(m_window.GetWidth(), m_window.GetHeight()));
    sprites.Begin();
    drawHud(*m_ui);
    sprites.End();
    sprites.SetScreenLayout(mainLayout);
}

void BotViewWindow::DrawLamps(ID3D11DeviceContext* context, ID3D11RenderTargetView* target) const
{
    // 四角を2つ塗るだけなので、描画の準備がいらない ClearView を使う（Windows 8 以降）
    Microsoft::WRL::ComPtr<ID3D11DeviceContext1> context1;
    if (FAILED(context->QueryInterface(IID_PPV_ARGS(context1.GetAddressOf())))) return;

    static constexpr float OFF[4] = { 0.12f, 0.12f, 0.14f, 1.0f };
    static constexpr float ACCEL[4] = { 1.0f, 0.63f, 0.2f, 1.0f };  // 音の同期の確認のグラフと同じ色
    static constexpr float DRIFT[4] = { 0.27f, 0.78f, 1.0f, 1.0f };

    // 左下はアイテム、右下はスピードメーターがあるので、下の真ん中に並べる
    const LONG unit = static_cast<LONG>(m_window.GetHeight()) / 16;
    const LONG center = static_cast<LONG>(m_window.GetWidth()) / 2;
    const LONG bottom = static_cast<LONG>(m_window.GetHeight()) - unit / 2;
    const D3D11_RECT accelRect = { center - unit * 3 - unit / 4, bottom - unit, center - unit / 4, bottom };
    const D3D11_RECT driftRect = { center + unit / 4, bottom - unit, center + unit * 3 + unit / 4, bottom };
    context1->ClearView(target, m_isAccel ? ACCEL : OFF, &accelRect, 1);
    context1->ClearView(target, m_isDrift ? DRIFT : OFF, &driftRect, 1);
}

void BotViewWindow::EmitBrakeLamp(const TransformData& pose, float bodyOffsetY, std::vector<GlowQuad>& out) const
{
    m_brakeLamp.Emit(pose, bodyOffsetY, m_camera.GetEye(), 1.0f, out);
}
