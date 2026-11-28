#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <string>
#include <DirectXMath.h>

/**
 * @brief 2D画像（UIやスプライト）を簡単に描画・操作するためのクラス
 */
class Sprite2D
{
private:
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pSRV; // テクスチャのデータ
    DirectX::XMFLOAT2 m_pos;                    // 画面上のXY座標
    DirectX::XMFLOAT2 m_scale;                  // 拡大縮小
    DirectX::XMFLOAT4 m_color;                  // RGBAカラー（半透明など）
    float m_rotation = 0.0f;                    // 回転角度（ラジアン）
    DirectX::XMFLOAT2 m_origin;                 // 回転・スケールの中心点

    // テクスチャの本来のサイズ
    float m_width = 0.0f;
    float m_height = 0.0f;

    // 画像の一部を切り取る（トリミング）ための変数
    RECT m_srcRect;
    bool m_useSrcRect = false;

public:
    Sprite2D();

    /**
     * @brief 画像ファイルを読み込む
     * @details 画像は TextureLibrary が1枚だけ持ち、同じパスのスプライトどうしで共有する
     * @param device D3D11デバイス
     * @param filepath 画像のパス（例: "Asset/Texture/ui.png"）
     * @return true 読み込み成功
     */
    bool Load(ID3D11Device* device, const std::string& filepath);

    /**
     * @brief 画面に描画する
     * @details 座標は 1280x720 の画面のピクセル（左上が 0,0）。黒帯やウィンドウの大きさは気にしなくてよい
     * @note シーンの DrawUI の中で呼ぶ（前後の Begin と End は SceneManager が呼ぶ）。それ以外の所では何も描かない
     */
    void Draw();

    // ==========================================
    // 基本的な操作（セッター）
    // ==========================================
    void SetPos(float x, float y) { m_pos = { x, y }; }
    void SetScale(float x, float y) { m_scale = { x, y }; }
    void SetColor(float r, float g, float b, float a) { m_color = { r, g, b, a }; }
    void SetRotation(float angle) { m_rotation = angle; }

    // UIの中心を原点にする（回転などを画像の中心で行いたい場合に呼ぶ）
    void SetOriginCenter() { m_origin = { m_width / 2.0f, m_height / 2.0f }; }

    // 原点を決める（切り取った範囲の左上からのピクセル。切り取った1マスの中心で拡大したい時に使う）
    void SetOrigin(float x, float y) { m_origin = { x, y }; }

    float GetWidth() const { return m_width; }   ///< 画像全体の幅（ピクセル）
    float GetHeight() const { return m_height; } ///< 画像全体の高さ（ピクセル）

    // ==========================================
    // 切り取り機能（ゲージ表現やスプライトシート用）
    // ==========================================

    /**
     * @brief UV座標 (0.0f ~ 1.0f) で画像の一部を切り取る
     * @details HPゲージの残量表現などに便利です。
     */
    void SetUVRect(float u, float v, float uw, float vh)
    {
        m_srcRect.left = static_cast<long>(u * m_width);
        m_srcRect.top = static_cast<long>(v * m_height);
        m_srcRect.right = static_cast<long>((u + uw) * m_width);
        m_srcRect.bottom = static_cast<long>((v + vh) * m_height);
        m_useSrcRect = true;
    }

    /**
     * @brief ピクセル単位で画像の一部を切り取る
     */
    void SetSourceRect(long x, long y, long width, long height)
    {
        m_srcRect.left = x;
        m_srcRect.top = y;
        m_srcRect.right = x + width;
        m_srcRect.bottom = y + height;
        m_useSrcRect = true;
    }

    /**
     * @brief 切り取りを解除して、画像全体を描画するように戻す
     */
    void ClearSourceRect()
    {
        m_useSrcRect = false;
    }

    void SetUV(float uLeft, float vTop, float uRight, float vBottom)
    {
        m_srcRect.left = static_cast<long>(uLeft * m_width);
        m_srcRect.top = static_cast<long>(vTop * m_height);
        m_srcRect.right = static_cast<long>(uRight * m_width);
        m_srcRect.bottom = static_cast<long>(vBottom * m_height);
        m_useSrcRect = true;
    }

    /**
     * @brief 画像を縦に均等に分割し、指定したコマ（段）を表示する
     * @param currentFrame 表示したいコマ番号（1始まり）
     * @param maxFrames 縦の総分割数
     */
    void SetVerticalFrame(int currentFrame, int maxFrames)
    {
        if (maxFrames <= 0) return;

        // 1始まりの番号を 0始まりの配列インデックスに変換し、安全な範囲に収める
        int index = currentFrame - 1;
        if (index < 0) index = 0;
        if (index >= maxFrames) index = maxFrames - 1;

        // 1段分の高さを計算
        float heightPerFrame = 1.0f / static_cast<float>(maxFrames);

        float vTop = index * heightPerFrame;
        float vBottom = vTop + heightPerFrame;

        // 先ほど作ったSetUVを呼ぶ
        SetUV(0.0f, vTop, 1.0f, vBottom);
    }
};