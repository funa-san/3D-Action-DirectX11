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
 * - メインスレッドだけで使う（Debug ビルドでは、ほかのスレッドから触ると assert で止まる）
 *
 * 一般的なイベントマネージャー（ID で宛先を決め、中身を std::any で運び、その場でも配る形）と違うところ
 * | 一般的な形 | この EventQueue | 理由 |
 * |---|---|---|
 * | 種類は enum、中身は std::any | 種類も中身も1つの struct（std::variant でためる） | 種類と中身の食い違いが実行時ではなくコンパイルで分かる。ヒープの確保もない |
 * | 即時と遅延の両方 | 遅延（Dispatch）だけ | 即時は送り手の処理の途中に受け手が割り込む。順番で結果が変わるこのゲームでは使わない |
 * | 宛先を ID で探す（unicast） | 種類ごとの受け手全員（broadcast）だけ | 特定の相手に頼む処理は結果を変えるので、知らせではなく直接呼ぶ |
 * | 受け手をいつでも増減できる | 準備の時だけ登録し、外さない | 受け手は持ち主と同じ寿命なので、外す仕組み（と、その間違い）が要らない |
 *
 * 受け手がコードから見えない弱点は、SetTraceSink で配った内容を書き出して補う
 */
#pragma once
#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

/**
 * @brief 知らせの種類として使える型であること
 * @details
 * - 中身だけを持つ構造体で、コピーできる（ためておく間に、送り手の変数が消えても中身が残るように）
 * - 名前（NAME）を持つ（SetTraceSink で配った内容を書き出す時に使う）
 * @code
 * struct ItemBoxTouched
 * {
 *     static constexpr std::string_view NAME = "ItemBoxTouched";
 *     uint8_t boxId = 0;
 * };
 * @endcode
 */
template <class E>
concept GameEvent = std::is_class_v<E>
    && std::copy_constructible<E>
    && requires { { E::NAME } -> std::convertible_to<std::string_view>; };

/// @brief E が Events... のどれか1つであること（登録していない種類を知らせようとしたら、コンパイルで止める）
template <class E, class... Events>
concept OneOfEvents = (std::same_as<E, Events> || ...);

/**
 * @class EventQueue
 * @brief 知らせの種類（型）を並べて作る、知らせをためて配る入れ物
 * @tparam Events 知らせの種類（GameEvent を満たす構造体）。同じ型を2回並べない
 */
template <GameEvent... Events>
class EventQueue
{
public:
    /// @brief どれか1種類の知らせ
    using Event = std::variant<Events...>;

    /// @brief ある種類の知らせを受け取る関数
    template <class E>
    using Handler = std::function<void(const E&)>;

    /**
     * @brief 配った内容を書き出す関数（開発用）
     * @details 引数は「知らせの名前」と「その知らせを受け取った受け手の数」。受け手が0なら、誰も聞いていない知らせ
     */
    using TraceSink = std::function<void(std::string_view eventName, std::size_t handlerCount)>;

    /// @brief 作ったスレッドを、このキューを使ってよいスレッドとして覚える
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
        AssertOwnerThread();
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
        AssertOwnerThread();
        m_pending.emplace_back(std::in_place_type<std::decay_t<E>>, std::forward<E>(event));
    }

    /**
     * @brief ためた知らせを、知らせた順に配る（1フレームの決まった位置で、持ち主が1回呼ぶ）
     * @details 配っている途中に知らされた物は、次の Dispatch に回る
     */
    void Dispatch()
    {
        AssertOwnerThread();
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

    /**
     * @brief 配った内容を書き出す先を決める（開発用。空の関数を渡すと止まる）
     * @details 「この知らせを誰が受け取るか」は送る側の行から見えない。実際に配った名前と受け手の数を出して確かめる
     * @param sink Dispatch で知らせを1つ配るたびに呼ぶ関数
     */
    void SetTraceSink(TraceSink sink) { m_traceSink = std::move(sink); }

private:
    std::tuple<std::vector<Handler<Events>>...> m_handlers; ///< 種類ごとの受け手（登録した順）
    std::vector<Event> m_pending;     ///< 次の Dispatch で配る知らせ（知らせた順）
    std::vector<Event> m_dispatching; ///< 今配っている知らせ（入れ替えて使い回す）
    bool m_isDispatching = false;     ///< 配っている途中か
    TraceSink m_traceSink;            ///< 配った内容の書き出し先（空なら書き出さない）
    std::thread::id m_ownerThread = std::this_thread::get_id(); ///< 使ってよいスレッド（作ったスレッド）

    /// @brief 1つの知らせを、その種類の受け手全員に配る
    template <class E>
    void Deliver(const E& event) const
    {
        const std::vector<Handler<E>>& handlers = std::get<std::vector<Handler<E>>>(m_handlers);
        if (m_traceSink)
        {
            m_traceSink(E::NAME, handlers.size());
        }
        for (const Handler<E>& handler : handlers)
        {
            handler(event);
        }
    }

    /// @brief 作ったスレッド以外から触っていないかを確かめる（Debug ビルドだけ。受け手の一覧に鍵を掛けていないため）
    void AssertOwnerThread() const
    {
        assert(std::this_thread::get_id() == m_ownerThread && "EventQueue はメインスレッドだけで使う");
    }
};
