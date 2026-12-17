#include "StringUtility.h"

#include <Windows.h>

std::string StringUtility::ToUtf8(const wchar_t* text)
{
    if (text == nullptr) return {};

    // 1回目で長さ（末尾の '\0' を含む）を聞き、2回目で書き込む
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};

    std::string result(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring StringUtility::ToWide(const std::string& text)
{
    // 1回目で長さ（末尾の '\0' を含む）を聞き、2回目で書き込む
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (size <= 1) return {};

    std::wstring result(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), size);
    return result;
}
