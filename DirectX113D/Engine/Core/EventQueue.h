/**
 * @file EventQueue.h
 * @brief 起きたことを知らせる仕組み（知らせる側は、受け手を知らずに済む）
 * @details
 * 知らせる側は Post で知らせをためるだけ。受け手は Subscribe で「この種類の知らせが欲しい」と登録しておく。
 * ためた知らせは、持ち主（シーン）が1フレームの決まった位置で Dispatch を呼んだ時に、まとめて配る。
 *
 * その場で受け手を動かさない（即時に配らない）理由
 * - このゲームは処理の順番で結果が変わる（物理・判定・送受信）。知らせた瞬間に受け手が動くと、その順番が崩れる
 * - 配る位置が1か所に決まっているので、毎フレーム同じ順番で配られる（知らせた順・登録した順）
 * - 配っている途中に知らせても、次の Dispatch に回るだけなので、知らせ合いが無限に続かない
 *
 * 決まり
 * - 使うのは、起きたことを結果を変えない受け手に伝える所だけ（音・UI・演出・リプレイの記録）。物理や判定には使わない
 * - 知らせの種類は型で表す。種類と中身が型で結び付いているので、取り違えはコンパイルで止まる
 * - Subscribe は準備の時だけ呼ぶ。受け手は、この EventQueue の持ち主（シーン）より長く生きる物にする
 * - メインスレッドだけで使う
 */
#pragma once
#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

/// @brief E が Events... のどれか1つであること（登録していない種類を知らせようとしたら、コンパイルで止める）
template <class E, class... Events>
concept OneOfEvents = (std::same_as<E, Events> || ...);

/**
 * @class EventQueue
 * @brief 知らせの種類（型）を並べて作る、知らせをためて配る入れ物
 * @tparam Events 知らせの種類。中身だけを持つ構造体にする（例：struct ItemBoxTouched { uint8_t boxId; ... };）
 */
template <class... Events>
class EventQueue
{
public:
    /// @brief どれか1種類の知らせ
    using Event = std::variant<Events...>;

    /// @brief ある種類の知らせを受け取る関数
    template <class E>
    using Handler = std::function<void(const E&)>;

    EventQueue() = default;

    // 受け手の一覧を持つので、コピーで同じ受け手が2回呼ばれる形にしない
    EventQueue(const EventQueue&) = delete;
    EventQueue& operator=(const EventQueue&) = delete;

    /**
     * @brief E の知らせを受け取る関数を登録する（準備の時だけ呼ぶ）
     * @param handler 知らせが配られた時に呼ぶ関数。登録した順に呼ばれる
     */
    template <class E>
        requires OneOfEvents<E, Events...>
    void Subscribe(Handler<E> handler)
    {
        assert(!m_isDispatching && "配っている途中に受け手を増やさない（準備の時に登録する）");
        std::get<std::vector<Handler<E>>>(m_handlers).push_back(std::move(handler));
    }

    /**
     * @brief 知らせをためる（受け手はまだ動かない。次の Dispatch で配られる）
     * @param event 知らせ
     */
    template <class E>
        requires OneOfEvents<std::decay_t<E>, Events...>
    void Post(E&& event)
    {
        m_pending.emplace_back(std::in_place_type<std::decay_t<E>>, std::forward<E>(event));
    }

    /**
     * @brief ためた知らせを、知らせた順に配る（1フレームの決まった位置で、持ち主が1回呼ぶ）
     * @details 配っている途中に知らされた物は、次の Dispatch に回る
     */
    void Dispatch()
    {
        assert(!m_isDispatching && "Dispatch の中から Dispatch を呼ばない");

        // 先に入れ替えてから配る。配っている途中に Post されても、今配っている一覧は変わらない
        m_dispatching.clear(); // 中身だけ消して、確保した領域は使い回す
        m_dispatching.swap(m_pending);

        m_isDispatching = true;
        for (const Event& event : m_dispatching)
        {
            std::visit([this](const auto& e) { Deliver(e); }, event);
        }
        m_isDispatching = false;
    }

    /// @brief まだ配っていない知らせを捨てる（シーンを抜ける時など）
    void Clear() { m_pending.clear(); }

    /// @brief まだ配っていない知らせの数
    std::size_t GetPendingCount() const { return m_pending.size(); }

private:
    std::tuple<std::vector<Handler<Events>>...> m_handlers; ///< 種類ごとの受け手（登録した順）
    std::vector<Event> m_pending;     ///< 次の Dispatch で配る知らせ（知らせた順）
    std::vector<Event> m_dispatching; ///< 今配っている知らせ（入れ替えて使い回す）
    bool m_isDispatching = false;     ///< 配っている途中か

    /// @brief 1つの知らせを、その種類の受け手全員に配る
    template <class E>
    void Deliver(const E& event) const
    {
        for (const Handler<E>& handler : std::get<std::vector<Handler<E>>>(m_handlers))
        {
            handler(event);
        }
    }
};
