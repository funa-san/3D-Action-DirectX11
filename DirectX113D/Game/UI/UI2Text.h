/**
 * @file UI2Text.h
 * @brief 画面に出す短いことばと数字を、画像から切り出して並べる（ゲーム画面とロビーで使い回す）
 * @details
 * ことばは ui2_words.png に縦に並べてあり、1つずつの幅は ui2_text.json に書いてある。
 * 数字はタイムと同じ画像（ui2_time_digits.png）を使い、1文字ずつの送り幅も ui2_text.json から読む。
 * どちらも白で描いてあるので、描く時に色を掛ける
 */
#pragma once
#include "Engine/Graphics/Sprite/Sprite2D.h"

#include <d3d11.h>
#include <memory>
#include <string>
#include <vector>

class UI2Text
{
public:
    /// @brief ことばの種類（ui2_words.png の上からの並び。1始まり）
    enum class Word
    {
        Ms = 1,        ///< ms
        Percent,       ///< %
        Waiting,       ///< 準備中
        Ready,         ///< 準備完了
        Room,          ///< 部屋
        Bot,           ///< BOT
        Delay,         ///< 遅延
        Loss,          ///< ロス
        LobbyHint,     ///< Enter 準備　Esc 部屋を出る
        ItemNone,      ///< アイテムなし
        ItemHint,      ///< 箱に触れると取れる
        ItemPicking,   ///< 取得中…
        ItemDash,      ///< ダッシュ
        ItemUse,       ///< E / LB で使う
        ItemLost,      ///< 取られた！
        ItemBoosting,  ///< ダッシュ中！
        NoticeArrived, ///< 届いた順なら
        NoticeTouched, ///< 、触った時刻で
        NoticeWins,    ///< の勝ち
        NoSignal,      ///< 通信なし
        You,           ///< YOU
        Jitter,        ///< 揺れ
        RoomSelectTitle, ///< 部屋を選んでください
        RoomAuto,      ///< おまかせ
        RoomAutoHint,  ///< 空いている部屋に入る
        Slash,         ///< /
        People,        ///< 人
        RoomRacing,    ///< レース中
        RoomFull,      ///< 満員
        RoomEmpty,     ///< だれもいません
        RoomWaiting,   ///< ロビーで待っています
        RoomSelectHint,///< ↑↓ 選ぶ　Enter / A 入る　Esc / B 戻る
        RoomEntering,  ///< 部屋に入っています…
        RoomLoading,   ///< 部屋の一覧を受け取っています…
        PredictNone,   ///< 先読みなし
        PredictLinear, ///< 直線で先読み
        PredictArc,    ///< 円弧で先読み
        PredictPhysics,///< 物理で先読み
        TrueGap,       ///< 本当の位置とのずれ
        CarLengths,    ///< 台分
        TrueCarHint,   ///< 薄い車が本当の位置
        ItemOil,       ///< オイル
        Spin,          ///< スピン！
        SpinOther,     ///< がスピン！
    };

    /// @brief 色（0〜1）
    struct Color { float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f; };

    /// @brief 画像と幅を読み込む
    void Init(ID3D11Device* device);

    /**
     * @brief ことばを描く
     * @param word 描くことば
     * @param x 左端
     * @param y 上端（1行の高さは 64 ピクセル × scale）
     * @param scale 大きさの倍率
     * @param color 色
     * @return 描いた幅（次のものを並べる位置に使う）
     */
    float DrawWord(Word word, float x, float y, float scale, const Color& color);

    /// @brief ことばの幅
    float GetWordWidth(Word word, float scale) const;

    /**
     * @brief 数字と記号（0〜9 + : - .）を並べて描く
     * @param text 描く文字（0〜9 と : - . だけ）
     * @param x 左端
     * @param y 上端（1文字の高さは 96 ピクセル × scale）
     * @param scale 大きさの倍率
     * @param color 色
     * @return 描いた幅
     */
    float DrawNumber(const std::string& text, float x, float y, float scale, const Color& color);

    /// @brief 数字を並べた時の幅
    float GetNumberWidth(const std::string& text, float scale) const;

    /**
     * @brief ことばと同じ行に、同じくらいの大きさの数字を並べる（「BOT 1」「部屋 2」「遅延 100ms」など）
     * @details 数字の画像はことばより字が大きく、1マスも高い（96 と 64）。
     * そのまま同じ大きさで並べると数字だけ大きく上に飛び出すので、字の高さをそろえ、縦の真ん中を合わせる
     * @param text 描く文字（0〜9 と : - . だけ）
     * @param x 左端
     * @param wordTop 並べることばの上端
     * @param wordScale 並べることばの大きさ
     * @param color 色
     * @param sizeRatio ことばに対する数字の大きさ（字の高さがそろうのは 0.55 くらい）
     * @return 描いた幅
     */
    float DrawNumberInline(const std::string& text, float x, float wordTop, float wordScale, const Color& color, float sizeRatio = 0.58f);

    /// @brief DrawNumberInline で並べた時の幅
    float GetNumberInlineWidth(const std::string& text, float wordScale, float sizeRatio = 0.58f) const
    {
        return GetNumberWidth(text, wordScale * sizeRatio);
    }

    static constexpr float WORD_ROW_HEIGHT = 64.0f;  ///< ことばの1行の高さ（ピクセル）
    static constexpr float DIGIT_CELL_HEIGHT = 96.0f;///< 数字の1マスの高さ（ピクセル）

private:
    static constexpr float DIGIT_CELL_WIDTH = 64.0f; ///< 数字の1マスの幅（ピクセル）
    static constexpr int DIGIT_COLUMNS = 7;          ///< 数字の画像の横のマス数

    /// 数字の画像の並び（上の段、下の段の順。ui2_time_digits.png と同じ）
    static constexpr const char* DIGIT_LAYOUT = "123456+7890:-.";

    std::unique_ptr<Sprite2D> m_words;
    std::unique_ptr<Sprite2D> m_digits;
    std::vector<float> m_wordWidths;   ///< ことばの幅（ピクセル。上からの順）
    std::string m_advanceChars;        ///< 送り幅を決めた文字の並び
    std::vector<float> m_advances;     ///< 1文字ずつの送り幅（ピクセル）

    /// @brief 1文字の送り幅（知らない文字は空白として半マス）
    float GetAdvance(char c) const;
};
