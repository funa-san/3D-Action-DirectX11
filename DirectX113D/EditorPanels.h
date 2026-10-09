/**
 * @file EditorPanels.h
 * @brief 右に Inspector、ゲーム画面の下にパネル（コンソールや通信モニター）
 * @details
 * タイトル・ロビー・レースのどのシーンも、同じ見た目・同じ計算で並べるための共通部品。
 * ゲーム画面の置き場所は ScreenLayout::CalculateBesidePanel で決まり、下のパネルも同じ計算で下に置く
 */
#pragma once
#include <functional>

class EditorPanels
{
public:
    /**
     * @brief 右側に固定したパネル（Inspector）を始める。幅は左端のドラッグで変えられる
     * @details 識別名は全シーンで同じなので、幅は1つだけ保存され、シーンを切り替えても変わらない。
     * 文章はパネルの右端で折り返す（狭いパネルでも切れない）
     * @param title 見出し（シーンごとに変えてよい）
     */
    void BeginInspector(const char* title);

    /// @brief 右側のパネルを閉じる
    void EndInspector();

    /**
     * @brief ゲーム画面の下に空いた所へパネルを置き、中身を描いてもらう（EndInspector の後に呼ぶ）
     * @param title 見出し（### の後ろは付けない。識別名は全シーンで同じものを使う）
     * @param drawContents 中身を描く関数
     */
    void DrawBottomPanel(const char* title, const std::function<void()>& drawContents) const;

    /// @brief ゲーム画面の下に、ログのコンソールを置く（EndInspector の後に呼ぶ）
    void DrawConsole() const;

    /// @brief 右側のパネルの今の幅（ゲーム画面はその左側に収める。まだ描いていなければ 0）
    float GetPanelWidth() const { return m_panelWidth; }

private:
    float m_panelWidth = 0.0f; ///< 右側のパネルの今の幅
};