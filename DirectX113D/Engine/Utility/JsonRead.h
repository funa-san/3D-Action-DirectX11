/**
 * @file JsonRead.h
 * @brief 設定ファイルのJSONから、形を確かめながら値を読む
 * @details
 * 手で書き換えたファイルの形が違っても例外で落ちないよう、読めない値は書き換えずに false を返す。
 * 「項目が無い」「型が違う」「配列が短い」をすべて同じに扱うので、呼び出し側は既定値を入れておくだけでよい。
 * （CarPhysics::LoadParams の「数値の項目だけ読む」やり方を、全部の設定ファイルで使えるようにしたもの）
 */
#pragma once
#include <DirectXMath.h>
#include <nlohmann/json.hpp>

#include <string>

namespace JsonRead
{
    /// @brief 見つからなかった時に返す空の値（そのまま次の読み込みに渡しても落ちない）
    const nlohmann::json& Empty();

    /**
     * @brief ファイルを開いて JSON として読む
     * @param path ファイルのパス
     * @param out 読んだ JSON
     * @return 開けない・JSONとして壊れている時は false（壊れている時は理由をログに出す）
     */
    bool LoadFile(const std::string& path, nlohmann::json& out);

    /**
     * @brief オブジェクトの子の値を取り出す
     * @return 無ければ空の値
     */
    const nlohmann::json& Child(const nlohmann::json& parent, const char* key);

    /**
     * @brief 配列の要素を取り出す
     * @return 範囲外なら空の値
     */
    const nlohmann::json& Element(const nlohmann::json& array, size_t index);

    /// @brief 数値なら読む（違えば out はそのまま）
    bool Float(const nlohmann::json& value, float& out);

    /// @brief 整数なら読む（違えば out はそのまま）
    bool Int(const nlohmann::json& value, int& out);

    /// @brief 文字列なら読む（違えば out はそのまま）
    bool String(const nlohmann::json& value, std::string& out);

    /**
     * @brief 数値の配列を読む
     * @details 先頭の count 個が全部数値の時だけ書き換える（途中まで書き換えて中途半端な値になるのを防ぐ）
     */
    bool Floats(const nlohmann::json& value, float* out, size_t count);

    /// @brief [x, y] を読む（違えば out はそのまま）
    bool Float2(const nlohmann::json& value, DirectX::XMFLOAT2& out);

    /// @brief [x, y, z] を読む（違えば out はそのまま）
    bool Float3(const nlohmann::json& value, DirectX::XMFLOAT3& out);
}
