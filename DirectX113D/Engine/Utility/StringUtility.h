/**
 * @file StringUtility.h
 * @brief 文字コードの変換（Windows の API はワイド文字、ログは UTF-8 のため）
 */
#pragma once
#include <string>

namespace StringUtility
{
    /**
     * @brief ワイド文字（UTF-16）を UTF-8 に直す
     * @param text 変換する文字列（nullptr なら空文字を返す）
     * @return UTF-8 の文字列
     */
    std::string ToUtf8(const wchar_t* text);

    /**
     * @brief UTF-8 の文字列を、Windows の関数に渡せるワイド文字（UTF-16）にする
     * @details 1文字ずつ広げるだけだと、日本語を含むパスが壊れるため
     * @param text UTF-8 の文字列
     * @return ワイド文字の文字列（変換できなければ空）
     */
    std::wstring ToWide(const std::string& text);
}