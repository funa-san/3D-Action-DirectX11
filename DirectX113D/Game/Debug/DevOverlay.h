/**
 * @file DevOverlay.h
 * @brief シーンの開発用画面（右の Inspector と、ゲーム画面の下のパネル）の窓口
 * @details
 * 開発用の画面の中身は開発ツールの層（Tools）にあり、ゲームの層からは見えない。
 * ゲームの層はこのインターフェースと、画面に渡すもの（Targets）だけを知る。中身を作る関数は Application が登録する。
 * 登録が無ければ（開発ツールを入れないビルド）、開発用の画面は出ない。
 *
 * シーンはお互いを直接 new して切り替えるので、コンストラクタで渡す代わりに、作る関数をシーンの種類ごとに1つだけ置く。
 * 種類は Targets の型で分ける（レースは RaceDebugTargets、タイトルは TitleDebugTargets ...）
 */
#pragma once
#include <functional>
#include <memory>

/// @brief シーンの開発用画面
class IDevOverlay
{
public:
    virtual ~IDevOverlay() = default;

    /// @brief 画面を描く（ImGui のフレームの中、シーンの Update から呼ぶ）
    virtual void Draw() = 0;

    /// @brief 右側のパネルの今の幅（ゲーム画面はその左側に収める。まだ描いていなければ 0）
    virtual float GetPanelWidth() const = 0;
};

/**
 * @brief 開発用画面を作る関数の置き場所（Targets の型ごとに1つ）
 * @tparam Targets 画面が見たり書き換えたりするものをまとめた型
 */
template <class Targets>
class DevOverlayFactory
{
public:
    using Factory = std::function<std::unique_ptr<IDevOverlay>(const Targets&)>;

    /// @brief 作る関数を登録する（Application が起動時に1回呼ぶ）
    static void Set(Factory factory) { Slot() = std::move(factory); }

    /**
     * @brief 開発用の画面を作る
     * @param targets 画面が見るもの（どれも持ち主はシーン。画面より長く生きる）
     * @return 作った画面（作る関数が登録されていなければ nullptr。その時は何も出さない）
     */
    static std::unique_ptr<IDevOverlay> Create(const Targets& targets)
    {
        const Factory& factory = Slot();
        return factory ? factory(targets) : nullptr;
    }

private:
    static Factory& Slot()
    {
        static Factory factory;
        return factory;
    }
};
