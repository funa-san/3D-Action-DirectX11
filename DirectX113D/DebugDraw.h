//#pragma once
//#include <d3d11.h>
//#include <DirectXMath.h>
//#include <vector>
//
//class DebugDraw
//{
//private:
//    struct Vertex {
//        DirectX::XMFLOAT3 pos;
//        DirectX::XMFLOAT4 color;
//    };
//
//    ID3D11VertexShader* m_vertexShader = nullptr;
//    ID3D11PixelShader* m_pixelShader = nullptr;
//    ID3D11InputLayout* m_inputLayout = nullptr;
//    ID3D11Buffer* m_vertexBuffer = nullptr;
//    ID3D11Buffer* m_constantBuffer = nullptr;
//
//    std::vector<Vertex> m_lineVertices;
//    const int MAX_LINES = 10000; // 一度に描ける最大本数
//
//public:
//    ~DebugDraw();
//    bool Init(ID3D11Device* device);
//
//    // 描画したい線を登録する関数
//    void AddLine(const DirectX::XMFLOAT3& p0, const DirectX::XMFLOAT3& p1, const DirectX::XMFLOAT4& color);
//
//    // 毎フレームの最後に一気に描画する関数
//    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX viewMatrix, DirectX::XMMATRIX projMatrix);
//};