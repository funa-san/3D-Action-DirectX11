/**
 * @file StringUtility.h
 * @brief 文字コードの変換（Windows の API はワイド文字、ログは UTF-8 のため）
 */
#pragma once
#include <Windows.h>
#include <string>

namespace StringUtility
{
    /**
     * @brief ワイド文字（UTF-16）を UTF-8 に直す
     * @param text 変換する文字列（nullptr なら空文字を返す）
     * @return UTF-8 の文字列
     */
    inline std::string ToUtf8(const wchar_t* text)
    {
        if (text == nullptr) return {};

        // 1回目で長さ（末尾の '\0' を含む）を聞き、2回目で書き込む
        const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
        if (size <= 1) return {};

        std::string result(static_cast<size_t>(size - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
        return result;
    }
}