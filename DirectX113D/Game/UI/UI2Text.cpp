#include "Game/UI/UI2Text.h"
#include "Engine/Utility/JsonRead.h"

#include <cstring>
#include <nlohmann/json.hpp>

void UI2Text::Init(ID3D11Device* device)
{
    m_words = std::make_unique<Sprite2D>();
    m_words->Load(device, "Asset/Texture/UI2/ui2_words.png");
    m_digits = std::make_unique<Sprite2D>();
    m_digits->Load(device, "Asset/Texture/UI2/ui2_time_digits.png");

    // 幅は画像を作った時に測って書き出してある（文字ごとに幅が違うので、並べる時に使う）
    nlohmann::json j;
    if (!JsonRead::LoadFile("Asset/Texture/UI2/ui2_text.json", j)) return;

    const nlohmann::json& widths = JsonRead::Child(j, "widths");
    if (widths.is_array())
    {
        for (const auto& w : widths) m_wordWidths.push_back(w.is_number() ? w.get<float>() : 0.0f);
    }

    JsonRead::String(JsonRead::Child(j, "timeChars"), m_advanceChars);
    const nlohmann::json& advances = JsonRead::Child(j, "timeAdvance");
    if (advances.is_array())
    {
        for (const auto& a : advances) m_advances.push_back(a.is_number() ? a.get<float>() : 0.0f);
    }
}

float UI2Text::GetWordWidth(Word word, float scale) const
{
    const size_t index = static_cast<size_t>(word) - 1;
    return (index < m_wordWidths.size()) ? m_wordWidths[index] * scale : 0.0f;
}

float UI2Text::DrawWord(Word word, float x, float y, float scale, const Color& color)
{
    const float width = GetWordWidth(word, scale);
    if (!m_words || width <= 0.0f) return 0.0f;

    // その行の、文字がある幅だけを切り出す（右の余白まで描くと、次に並べるものと重なる）
    const int row = static_cast<int>(word) - 1;
    m_words->SetSourceRect(0, static_cast<long>(row * WORD_ROW_HEIGHT),
        static_cast<long>(width / scale), static_cast<long>(WORD_ROW_HEIGHT));
    m_words->SetPos(x, y);
    m_words->SetScale(scale, scale);
    m_words->SetColor(color.r, color.g, color.b, color.a);
    m_words->Draw();
    return width;
}

float UI2Text::GetAdvance(char c) const
{
    const size_t index = m_advanceChars.find(c);
    if (index == std::string::npos || index >= m_advances.size()) return DIGIT_CELL_WIDTH * 0.5f;
    return m_advances[index];
}

float UI2Text::GetNumberWidth(const std::string& text, float scale) const
{
    float width = 0.0f;
    for (char c : text) width += GetAdvance(c) * scale;
    return width;
}

float UI2Text::DrawNumber(const std::string& text, float x, float y, float scale, const Color& color)
{
    if (!m_digits) return 0.0f;

    m_digits->SetScale(scale, scale);
    m_digits->SetColor(color.r, color.g, color.b, color.a);

    float cursor = x;
    for (char c : text)
    {
        const float advance = GetAdvance(c) * scale;
        const char* found = std::strchr(DIGIT_LAYOUT, c);
        if (c != '\0' && found)
        {
            // 文字はマスの真ん中に描いてあるので、送り幅の真ん中にマスの真ん中が来るように置く
            const int index = static_cast<int>(found - DIGIT_LAYOUT);
            const int col = index % DIGIT_COLUMNS;
            const int row = index / DIGIT_COLUMNS;
            m_digits->SetSourceRect(static_cast<long>(col * DIGIT_CELL_WIDTH), static_cast<long>(row * DIGIT_CELL_HEIGHT),
                static_cast<long>(DIGIT_CELL_WIDTH), static_cast<long>(DIGIT_CELL_HEIGHT));
            m_digits->SetPos(cursor + advance * 0.5f - DIGIT_CELL_WIDTH * 0.5f * scale, y);
            m_digits->Draw();
        }
        cursor += advance;
    }
    return cursor - x;
}

float UI2Text::DrawNumberInline(const std::string& text, float x, float wordTop, float wordScale, const Color& color, float sizeRatio)
{
    // ことばも数字も、字は1マスの縦の真ん中に描いてある。真ん中どうしを合わせる
    const float digitScale = wordScale * sizeRatio;
    const float centerY = wordTop + WORD_ROW_HEIGHT * wordScale * 0.5f;
    return DrawNumber(text, x, centerY - DIGIT_CELL_HEIGHT * digitScale * 0.5f, digitScale, color);
}

float UI2Text::GetNumberInlineWidth(const std::string& text, float wordScale, float sizeRatio) const
{
    return GetNumberWidth(text, wordScale * sizeRatio);
}
