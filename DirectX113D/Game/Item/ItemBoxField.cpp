#include "Game/Item/ItemBoxField.h"
#include "Game/Stage/StageManager.h"
#include "Game/Stage/RoadMeshGenerator.h"

#include <cmath>
#include <vector>

namespace
{
    /// @brief 箱の見た目に使う絵
    constexpr const char* BOX_TEXTURE_PATH = "Asset/Texture/ItemBox.png";
}

void ItemBoxField::Init(ID3D11Device* device, const StageManager& stage)
{
    for (size_t i = 0; i < m_boxes.size(); ++i)
    {
        m_boxes[i].pos = ComputePosition(stage, ITEM_BOXES[i]);
    }
    Reset();
    CreateBoxModel(device);
}

void ItemBoxField::Reset()
{
    for (Box& box : m_boxes)
    {
        box.state = BoxState::Available;
        box.respawnLocalMs = 0;
    }
}

std::optional<ItemBoxTouch> ItemBoxField::FindTouch(const DirectX::XMFLOAT2& from, const DirectX::XMFLOAT2& to,
    uint32_t stepStartMs, uint32_t stepEndMs) const
{
    std::optional<ItemBoxTouch> earliest;
    float earliestFraction = 2.0f;

    for (size_t i = 0; i < m_boxes.size(); ++i)
    {
        const Box& box = m_boxes[i];
        if (box.state != BoxState::Available) continue;

        const std::optional<float> fraction = FindEnterFraction(from, to, { box.pos.x, box.pos.z }, ITEM_TOUCH_DISTANCE);
        if (!fraction || *fraction >= earliestFraction) continue;

        // 触れた瞬間の時刻を、ステップの中で補間する（ゴールラインを越えた瞬間の時刻と同じ求め方）
        const uint32_t stepMs = stepEndMs - stepStartMs;
        earliestFraction = *fraction;
        earliest = ItemBoxTouch{
            static_cast<uint8_t>(i),
            stepStartMs + static_cast<uint32_t>(std::lround(static_cast<float>(stepMs) * *fraction)) };
    }
    return earliest;
}

void ItemBoxField::MarkPending(uint8_t boxId)
{
    if (boxId >= m_boxes.size()) return;
    m_boxes[boxId].state = BoxState::Pending;
}

void ItemBoxField::MarkHiddenByOther(uint8_t boxId, uint32_t showAgainLocalMs)
{
    if (!IsAvailable(boxId)) return;
    m_boxes[boxId].state = BoxState::HiddenByOther;
    m_boxes[boxId].respawnLocalMs = showAgainLocalMs;
}

void ItemBoxField::MarkTaken(uint8_t boxId, uint32_t respawnLocalMs)
{
    if (boxId >= m_boxes.size()) return;
    m_boxes[boxId].state = BoxState::Taken;
    m_boxes[boxId].respawnLocalMs = respawnLocalMs;
}

void ItemBoxField::MarkAvailable(uint8_t boxId)
{
    if (boxId >= m_boxes.size()) return;

    // 取られて戻るのを待っている箱は、そのまま待つ（取り消しで戻すのは、自分が仮に隠した箱だけ）
    if (m_boxes[boxId].state == BoxState::Pending) m_boxes[boxId].state = BoxState::Available;
}

void ItemBoxField::Update(uint32_t nowLocalMs)
{
    for (Box& box : m_boxes)
    {
        // 32bit の時刻は一周するので、引き算してから符号付きで比べる
        const bool isWaiting = (box.state == BoxState::Taken || box.state == BoxState::HiddenByOther);
        if (isWaiting && static_cast<int32_t>(nowLocalMs - box.respawnLocalMs) >= 0)
        {
            box.state = BoxState::Available;
        }
    }
}

void ItemBoxField::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, uint32_t nowLocalMs)
{
    if (!m_model) return;

    // 回して「取れる物」だと分かるようにする（時刻から角度を決めるので、FPS に関係なく同じ速さ）
    const float spinDeg = std::fmod(static_cast<float>(nowLocalMs % 360000u) * 0.001f * SPIN_DEG_PER_SEC, 360.0f);
    const DirectX::XMMATRIX rotation =
        DirectX::XMMatrixRotationRollPitchYaw(DirectX::XMConvertToRadians(30.0f), DirectX::XMConvertToRadians(spinDeg), 0.0f);
    const DirectX::XMMATRIX scale = DirectX::XMMatrixScaling(BOX_HALF_SIZE, BOX_HALF_SIZE, BOX_HALF_SIZE);

    for (const Box& box : m_boxes)
    {
        if (box.state != BoxState::Available) continue;

        const DirectX::XMMATRIX world = scale * rotation * DirectX::XMMatrixTranslation(box.pos.x, box.pos.y, box.pos.z);
        m_model->Draw(context, world, view, proj, { 1.0f, 1.0f }, DRAW_ALPHA);
    }
}

DirectX::XMFLOAT3 ItemBoxField::ComputePosition(const StageManager& stage, const ItemBoxPlacement& placement)
{
    const int pointCount = stage.GetTotalPointsCount();
    if (pointCount < 2) return { 0.0f, FLOAT_HEIGHT, 0.0f };

    // 進行度と同じ物差し：ゴールラインの点から、1周の割合 × 点の数だけ進んだ所
    const float pointIndex = static_cast<float>(stage.GetGoalLineIndex()) + placement.lapPoint * static_cast<float>(pointCount);
    const int index = static_cast<int>(std::floor(pointIndex));
    const float t = pointIndex - static_cast<float>(index);

    // 範囲外の番号は GetCenterPoint がコースを一周して読む
    const DirectX::XMFLOAT3 a = stage.GetCenterPoint(index);
    const DirectX::XMFLOAT3 b = stage.GetCenterPoint(index + 1);

    // 進む向きの左（Y が上の左手系で、前が +Z なら左は −X）
    float dirX = b.x - a.x;
    float dirZ = b.z - a.z;
    const float length = std::hypot(dirX, dirZ);
    if (length > 0.0001f)
    {
        dirX /= length;
        dirZ /= length;
    }
    const float leftX = -dirZ;
    const float leftZ = dirX;

    return {
        a.x + (b.x - a.x) * t + leftX * placement.lateralOffset,
        a.y + (b.y - a.y) * t + FLOAT_HEIGHT,
        a.z + (b.z - a.z) * t + leftZ * placement.lateralOffset };
}

std::optional<float> ItemBoxField::FindEnterFraction(const DirectX::XMFLOAT2& from, const DirectX::XMFLOAT2& to,
    const DirectX::XMFLOAT2& center, float radius)
{
    // 線分 p(t) = from + t * (to - from) と円 |p - center| = radius が交わる t を解く（2次方程式）
    const float dx = to.x - from.x;
    const float dz = to.y - from.y;
    const float fx = from.x - center.x;
    const float fz = from.y - center.y;

    const float c = fx * fx + fz * fz - radius * radius;
    if (c <= 0.0f) return 0.0f; // 始めから円の中

    const float a = dx * dx + dz * dz;
    if (a < 1.0e-6f) return std::nullopt; // 止まっていて、円の外

    const float b = 2.0f * (fx * dx + fz * dz);
    const float discriminant = b * b - 4.0f * a * c;
    if (discriminant < 0.0f) return std::nullopt; // 円の横を通り過ぎた

    // 小さい方の解が「入った所」
    const float t = (-b - std::sqrt(discriminant)) / (2.0f * a);
    if (t < 0.0f || t > 1.0f) return std::nullopt;
    return t;
}

bool ItemBoxField::CreateBoxModel(ID3D11Device* device)
{
    // 大きさ 1 の立方体（面ごとに法線と UV を持たせる。大きさは描く時に BOX_HALF_SIZE 倍する）
    struct Face { DirectX::XMFLOAT3 normal, right, up; };
    const Face faces[] = {
        { {  0,  0, -1 }, {  1, 0,  0 }, { 0, 1,  0 } },
        { {  0,  0,  1 }, { -1, 0,  0 }, { 0, 1,  0 } },
        { { -1,  0,  0 }, {  0, 0, -1 }, { 0, 1,  0 } },
        { {  1,  0,  0 }, {  0, 0,  1 }, { 0, 1,  0 } },
        { {  0,  1,  0 }, {  1, 0,  0 }, { 0, 0,  1 } },
        { {  0, -1,  0 }, {  1, 0,  0 }, { 0, 0, -1 } },
    };

    std::vector<RoadVertex> vertices;
    std::vector<UINT> indices;
    for (const Face& face : faces)
    {
        const UINT base = static_cast<UINT>(vertices.size());
        const float corners[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };
        const float uvs[4][2] = { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 } };
        for (int i = 0; i < 4; ++i)
        {
            RoadVertex v;
            v.pos = {
                face.normal.x + face.right.x * corners[i][0] + face.up.x * corners[i][1],
                face.normal.y + face.right.y * corners[i][0] + face.up.y * corners[i][1],
                face.normal.z + face.right.z * corners[i][0] + face.up.z * corners[i][1] };
            v.normal = face.normal;
            v.uv = { uvs[i][0], uvs[i][1] };
            vertices.push_back(v);
        }
        // 表から見て時計回り（D3D11 の既定の表面）
        indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }

    m_model = std::make_unique<Model>();
    return m_model->CreateFromDynamicMesh(device, vertices, indices, BOX_TEXTURE_PATH);
}