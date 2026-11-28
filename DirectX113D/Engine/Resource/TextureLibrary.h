/**
 * @file TextureLibrary.h
 * @brief 画像ファイルから作ったテクスチャを、パスごとに1枚だけ持って使い回す
 * @details
 * 同じ画像を何か所で読んでも、GPU のメモリに載るのは1枚だけ（ModelFactory のテクスチャ版）。
 * シーンを切り替えても残るので、ロビーとレースを行き来するたびに読み直すこともない。
 *
 * 使う側は、受け取った Texture（中身は ComPtr）を自分で持つ。
 * Clear で一覧を空にしても、使っている側が持っている間はテクスチャは消えない（参照カウントで守られる）
 */
#pragma once
#include <d3d11.h>
#include <wrl/client.h>

#include <string>
#include <unordered_map>

/// @brief 読み込んだテクスチャ1枚
struct Texture
{
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv; ///< シェーダーに渡す形
    UINT width = 0;  ///< 画像の幅（ピクセル）
    UINT height = 0; ///< 画像の高さ（ピクセル）

    /// @brief 読み込めているか
    explicit operator bool() const { return srv != nullptr; }
};

class TextureLibrary
{
public:
    /// @brief インスタンスを取得する（アプリに1つだけ）
    static TextureLibrary& Instance();

    /**
     * @brief テクスチャを取得する（まだ読んでいなければ、ここで読む）
     * @details 遠くや縮小した時に模様がちらつかないよう、縮小した画像（ミップマップ）も一緒に作る。
     * 読めなかった時は、理由をログに出して空の Texture を返す（覚えないので、次に呼んだらもう一度読む）
     * @param device D3D11 デバイス
     * @param path 画像のパス（UTF-8。例: "Asset/Texture/ui.png"）
     * @return 読み込んだテクスチャ（失敗したら空）
     */
    Texture Load(ID3D11Device* device, const std::string& path);

    /// @brief 覚えているテクスチャをすべて手放す（アプリの終わりに、デバイスより先に呼ぶ）
    void Clear() { m_textures.clear(); }

    /// @brief 今覚えているテクスチャの枚数（開発用の表示に使う）
    size_t GetCount() const { return m_textures.size(); }

private:
    std::unordered_map<std::string, Texture> m_textures; ///< パス → テクスチャ

    TextureLibrary() = default;
    TextureLibrary(const TextureLibrary&) = delete;
    TextureLibrary& operator=(const TextureLibrary&) = delete;
};
