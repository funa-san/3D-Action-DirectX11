/**
 * @file EditorPanels.h
 * @brief 右に Inspector、ゲーム画面の下にコンソール
 * @details
 * タイトル・ロビー・レースのどのシーンも、同じ見た目・同じ計算で並べるための共通部品。
 * ゲーム画面の置き場所は ScreenLayout::CalculateBesidePanel で決まり、コンソールも同じ計算で下に置く
 */
#pragma once

class EditorPanels
{
public:
    /**
     * @brief 右側に固定したパネル（Inspector）を始める。幅は左端のドラッグで変えられる
     * @details 識別名は全シーンで同じなので、幅は1つだけ保存され、シーンを切り替えても変わらない
     * @param title 見出し（シーンごとに変えてよい）
     */
    void BeginInspector(const char* title);

    /// @brief 右側のパネルを閉じる
    void EndInspector();

    /// @brief ゲーム画面の下に空いた所へ、ログのコンソールを置く（EndInspector の後に呼ぶ）
    void DrawConsole() const;

    /// @brief 右側のパネルの今の幅（ゲーム画面はその左側に収める。まだ描いていなければ 0）
    float GetPanelWidth() const { return m_panelWidth; }

private:
    float m_panelWidth = 0.0f; ///< 右側のパネルの今の幅
};