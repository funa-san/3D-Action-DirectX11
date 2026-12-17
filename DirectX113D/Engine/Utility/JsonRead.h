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

#include <fstream>
#include <iostream>
#include <string>

namespace JsonRead
{
    /// @brief 見つからなかった時に返す空の値（そのまま次の読み込みに渡しても落ちない）
    inline const nlohmann::json& Empty()
    {
        static const nlohmann::json EMPTY;
        return EMPTY;
    }

    /**
     * @brief ファイルを開いて JSON として読む
     * @param path ファイルのパス
     * @param out 読んだ JSON
     * @return 開けない・JSONとして壊れている時は false（壊れている時は理由をログに出す）
     */
    inline bool LoadFile(const std::string& path, nlohmann::json& out)
    {
        // ファイルが無いのは初回起動などで普通にあるので、ログを出すかは呼び出し側に任せる
        std::ifstream file(path);
        if (!file.is_open()) return false;

        try
        {
            file >> out;
            return true;
        }
        catch (const nlohmann::json::exception& e)
        {
            std::cout << "[Config Error] Failed to parse " << path << ": " << e.what() << std::endl;
            return false;
        }
    }

    /**
     * @brief オブジェクトの子の値を取り出す
     * @return 無ければ空の値
     */
    inline const nlohmann::json& Child(const nlohmann::json& parent, const char* key)
    {
        if (!parent.is_object()) return Empty();
        const auto it = parent.find(key);
        return (it != parent.end()) ? *it : Empty();
    }

    /**
     * @brief 配列の要素を取り出す
     * @return 範囲外なら空の値
     */
    inline const nlohmann::json& Element(const nlohmann::json& array, size_t index)
    {
        if (!array.is_array() || index >= array.size()) return Empty();
        return array[index];
    }

    /// @brief 数値なら読む（違えば out はそのまま）
    inline bool Float(const nlohmann::json& value, float& out)
    {
        if (!value.is_number()) return false;
        out = value.get<float>();
        return true;
    }

    /// @brief 整数なら読む（違えば out はそのまま）
    inline bool Int(const nlohmann::json& value, int& out)
    {
        if (!value.is_number_integer()) return false;
        out = value.get<int>();
        return true;
    }

    /// @brief 文字列なら読む（違えば out はそのまま）
    inline bool String(const nlohmann::json& value, std::string& out)
    {
        if (!value.is_string()) return false;
        out = value.get<std::string>();
        return true;
    }

    /**
     * @brief 数値の配列を読む
     * @details 先頭の count 個が全部数値の時だけ書き換える（途中まで書き換えて中途半端な値になるのを防ぐ）
     */
    inline bool Floats(const nlohmann::json& value, float* out, size_t count)
    {
        if (!value.is_array() || value.size() < count) return false;

        for (size_t i = 0; i < count; ++i)
        {
            if (!value[i].is_number()) return false;
        }
        for (size_t i = 0; i < count; ++i)
        {
            out[i] = value[i].get<float>();
        }
        return true;
    }

    /// @brief [x, y] を読む（違えば out はそのまま）
    inline bool Float2(const nlohmann::json& value, DirectX::XMFLOAT2& out)
    {
        float v[2];
        if (!Floats(value, v, 2)) return false;
        out = { v[0], v[1] };
        return true;
    }

    /// @brief [x, y, z] を読む（違えば out はそのまま）
    inline bool Float3(const nlohmann::json& value, DirectX::XMFLOAT3& out)
    {
        float v[3];
        if (!Floats(value, v, 3)) return false;
        out = { v[0], v[1], v[2] };
        return true;
    }
}
