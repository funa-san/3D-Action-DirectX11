#include "Game/Replay/ReplayItemView.h"

#include <imgui.h>

void ReplayItemView::Init(ID3D11Device* device, const StageManager& stage, const std::vector<ReplayItemEvent>& events, uint8_t myClientId)
{
    // 箱は本編と同じ置き場所に置く
    m_boxes.Init(device, stage);
    m_timeline.Init(events, myClientId);
}

void ReplayItemView::Update(int32_t nowMs)
{
    // 戻る時刻が来たかは m_timeline が見ているので、ここは当てるだけ
    m_boxes.Reset();
    const ReplayItemTimeline::BoxViews boxes = m_timeline.ComputeBoxes(nowMs);
    for (uint8_t boxId = 0; boxId < ITEM_BOX_COUNT; ++boxId)
    {
        switch (boxes[boxId].state)
        {
        case ReplayItemTimeline::BoxState::Pending:
            m_boxes.MarkPending(boxId);
            break;
        case ReplayItemTimeline::BoxState::Taken:
            // GO からの時刻を、そのまま時計の値として使う（比べるのは差なので負でもいい）
            m_boxes.MarkTaken(boxId, static_cast<uint32_t>(boxes[boxId].respawnMs));
            break;
        case ReplayItemTimeline::BoxState::Available:
            break;
        }
    }
}

void ReplayItemView::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, int32_t nowMs)
{
    if (!m_isVisible) return;
    m_boxes.Draw(context, view, proj, static_cast<uint32_t>(nowMs));
}

std::optional<int32_t> ReplayItemView::DrawGUI(int32_t nowMs)
{
    ImGui::Checkbox("アイテムの箱を表示", &m_isVisible);

    const std::vector<ReplayItemTimeline::Row>& rows = m_timeline.GetRows();
    if (rows.empty())
    {
        ImGui::TextDisabled("この記録にはアイテムの取り合いがありません");
        return std::nullopt;
    }

    // ---- まとめ ----
    ImGui::Text("自分が取った %d 回　／　届いた順と違う人が取った %d 回",
        m_timeline.GetMyTakeCount(), m_timeline.GetDecidedByTimeCount());

    // ---- 出来事 ----
    ImGui::SeparatorText("出来事（時刻は GO から）");
    ImGui::TextDisabled("「見る」で、その%d秒前から 0.25x で再生します。黄色は、届いた順ならほかの人が取っていた場面です",
        static_cast<int>(JUMP_BEFORE_MS / 1000));

    std::optional<int32_t> jumpMs;
    const ImVec4 yellow(1.0f, 0.85f, 0.2f, 1.0f);
    for (int i = 0; i < static_cast<int>(rows.size()); ++i)
    {
        const ReplayItemTimeline::Row& row = rows[i];
        ImGui::PushID(i);
        if (ImGui::SmallButton("見る"))
        {
            jumpMs = row.timeMs - JUMP_BEFORE_MS;
        }
        ImGui::SameLine();

        // まだ来ていない出来事は薄く出す（今どこまで進んだかが分かるように）
        const ImVec4 color = row.isDecidedByTime ? yellow
            : ImGui::GetStyleColorVec4(row.timeMs <= nowMs ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        ImGui::TextColored(color, "%.2f 秒　%s", static_cast<float>(row.timeMs) / 1000.0f, row.text.c_str());
        ImGui::PopID();
    }
    return jumpMs;
}