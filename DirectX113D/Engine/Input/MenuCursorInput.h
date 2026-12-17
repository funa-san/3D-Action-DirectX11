/**
 * @file MenuCursorInput.h
 * @brief メニューの上下選択の入力（上下キー・十字キー・左スティック）を、1回分の「上へ / 下へ」に直す
 * @details
 * スティックは倒しっぱなしでも1回しか動かさず、中央近くまで戻したらまた動かせるようにする。
 * 前はロビー（モード選択・部屋の一覧）とリザルトの選択に同じ処理が3つあったので、ここにまとめた。
 * 入力は IInputDevice から読むので、偽物の入力を渡してテストできる
 */
#pragma once

class IInputDevice;

class MenuCursorInput
{
public:
    static constexpr float STICK_PRESS = 0.5f;   ///< スティックをこれより倒したら1回動かす
    static constexpr float STICK_RELEASE = 0.2f; ///< スティックがこれより中央に戻ったら、また動かせる

    /**
     * @brief このフレームの上下の入力を読む（選択している間、毎フレーム1回呼ぶ）
     * @param input 入力の窓口
     * @return 上なら -1、下なら +1、どちらでもなければ 0
     */
    int Read(const IInputDevice& input);

    /// @brief スティックを倒しっぱなしの扱いを解く（画面が切り替わった時など）
    void Reset() { m_isStickHeld = false; }

private:
    bool m_isStickHeld = false; ///< スティックを倒したまま（戻すまで次は動かさない）
};
