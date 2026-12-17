// ModelConverter: FBX / OBJ / glTF などのモデルを、ゲームが読む .mymesh に変換する
//
// .mymesh の並び（Model::LoadMyMesh と同じ。すべてリトルエンディアン）
//   uint32 vertexCount, indexCount, materialCount, subsetCount
//   材質 × materialCount : uint32 長さ + テクスチャのファイル名（終端なし。Asset/Model/Texture/ からの相対）
//   区切り × subsetCount : uint32 materialIndex, indexStart, indexCount
//   頂点   × vertexCount : float pos[3], normal[3], uv[2]（32バイト）
//   インデックス × indexCount : uint32
//
// 使い方
//   ModelConverter <入力モデル> [出力.mymesh] [--bake] [--scale 値] [--no-join]
//   ModelConverter --info <ファイル.mymesh>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    struct Vertex
    {
        float pos[3];
        float normal[3];
        float uv[2];
    };
    static_assert(sizeof(Vertex) == 32, "ゲーム側の MyEngine::Vertex と同じ大きさにする");

    struct Subset
    {
        uint32_t materialIndex;
        uint32_t indexStart;
        uint32_t indexCount;
    };
    static_assert(sizeof(Subset) == 12, "ゲーム側の BinaryMeshSubset と同じ大きさにする");

    constexpr uint32_t MAX_TEXTURE_PATH_LENGTH = 260; // ゲーム側の上限と同じ

    struct Options
    {
        fs::path input;
        fs::path output;
        bool bake = false;   // ノードの移動・回転・拡縮を頂点に焼き込む
        bool join = true;    // 同じ頂点をまとめる
        float scale = 1.0f;  // 座標に掛ける倍率
    };

    void PrintUsage()
    {
        std::cout <<
            "使い方:\n"
            "  ModelConverter <入力モデル> [出力.mymesh] [オプション]\n"
            "  ModelConverter --info <ファイル.mymesh>\n"
            "\n"
            "オプション:\n"
            "  --bake       ノードの移動・回転・拡縮を頂点に焼き込む（部品の位置がずれる時に）\n"
            "  --scale <s>  座標に s を掛ける\n"
            "  --no-join    同じ頂点をまとめない\n"
            "\n"
            "テクスチャはファイル名だけが書き込まれる。画像は DirectX113D/Asset/Model/Texture/ に置くこと。\n";
    }

    // 埋め込みテクスチャ（"*0" など）を出力の横に書き出し、そのファイル名を返す
    std::string ExtractEmbeddedTexture(const aiScene* scene, const char* ref, const fs::path& output)
    {
        const aiTexture* tex = scene->GetEmbeddedTexture(ref);
        if (!tex) return {};
        if (tex->mHeight != 0)
        {
            std::cerr << "  [警告] 圧縮されていない埋め込みテクスチャは書き出せない: " << ref << "\n";
            return {};
        }

        std::string ext = tex->achFormatHint[0] ? tex->achFormatHint : "bin";
        std::string base;
        if (tex->mFilename.length > 0)
        {
            base = fs::path(tex->mFilename.C_Str()).stem().string();
        }
        if (base.empty())
        {
            base = output.stem().string() + "_tex" + std::string(ref[0] == '*' ? ref + 1 : ref);
        }

        const std::string fileName = base + "." + ext;
        const fs::path dest = output.parent_path() / fileName;
        std::ofstream out(dest, std::ios::binary);
        out.write(reinterpret_cast<const char*>(tex->pcData), tex->mWidth);
        std::cout << "  埋め込みテクスチャを書き出した: " << dest.string() << "\n";
        return fileName;
    }

    std::string TextureNameOf(const aiScene* scene, const aiMaterial* mat, const fs::path& output)
    {
        aiString path;
        bool found = false;
        for (aiTextureType type : { aiTextureType_DIFFUSE, aiTextureType_BASE_COLOR })
        {
            if (mat->GetTextureCount(type) > 0 && mat->GetTexture(type, 0, &path) == AI_SUCCESS)
            {
                found = true;
                break;
            }
        }
        if (!found || path.length == 0) return {};

        if (path.C_Str()[0] == '*' || scene->GetEmbeddedTexture(path.C_Str()))
        {
            return ExtractEmbeddedTexture(scene, path.C_Str(), output);
        }

        // フォルダは捨ててファイル名だけにする（Windows の区切りにも対応）
        std::string s = path.C_Str();
        const size_t slash = s.find_last_of("/\\");
        if (slash != std::string::npos) s = s.substr(slash + 1);
        return s;
    }

    int Convert(const Options& opt)
    {
        unsigned flags =
            aiProcess_Triangulate |
            aiProcess_ConvertToLeftHanded |  // DirectX 向け（左手系・UV上下・時計回り）
            aiProcess_GenSmoothNormals |     // 法線が無い時だけ作る
            aiProcess_SortByPType |
            aiProcess_ValidateDataStructure;
        if (opt.join) flags |= aiProcess_JoinIdenticalVertices;
        if (opt.bake) flags |= aiProcess_PreTransformVertices;

        Assimp::Importer importer;
        importer.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE, aiPrimitiveType_POINT | aiPrimitiveType_LINE);
        const aiScene* scene = importer.ReadFile(opt.input.string(), flags);
        if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || scene->mNumMeshes == 0)
        {
            std::cerr << "[エラー] 読み込めない: " << importer.GetErrorString() << "\n";
            return 1;
        }

        // 材質
        std::vector<std::string> textures(scene->mNumMaterials);
        for (unsigned i = 0; i < scene->mNumMaterials; i++)
        {
            textures[i] = TextureNameOf(scene, scene->mMaterials[i], opt.output);
            if (textures[i].size() > MAX_TEXTURE_PATH_LENGTH)
            {
                std::cerr << "[エラー] テクスチャ名が長すぎる: " << textures[i] << "\n";
                return 1;
            }
        }

        // 頂点・インデックス・区切り
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<Subset> subsets;

        for (unsigned m = 0; m < scene->mNumMeshes; m++)
        {
            const aiMesh* mesh = scene->mMeshes[m];
            if (!(mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;

            const uint32_t base = static_cast<uint32_t>(vertices.size());
            for (unsigned v = 0; v < mesh->mNumVertices; v++)
            {
                Vertex vert{};
                const aiVector3D& p = mesh->mVertices[v];
                vert.pos[0] = p.x * opt.scale;
                vert.pos[1] = p.y * opt.scale;
                vert.pos[2] = p.z * opt.scale;
                if (mesh->HasNormals())
                {
                    const aiVector3D& n = mesh->mNormals[v];
                    vert.normal[0] = n.x; vert.normal[1] = n.y; vert.normal[2] = n.z;
                }
                if (mesh->HasTextureCoords(0))
                {
                    vert.uv[0] = mesh->mTextureCoords[0][v].x;
                    vert.uv[1] = mesh->mTextureCoords[0][v].y;
                }
                vertices.push_back(vert);
            }

            Subset subset{ mesh->mMaterialIndex, static_cast<uint32_t>(indices.size()), 0 };
            for (unsigned f = 0; f < mesh->mNumFaces; f++)
            {
                const aiFace& face = mesh->mFaces[f];
                if (face.mNumIndices != 3) continue;
                for (unsigned k = 0; k < 3; k++) indices.push_back(base + face.mIndices[k]);
            }
            subset.indexCount = static_cast<uint32_t>(indices.size()) - subset.indexStart;
            if (subset.indexCount > 0) subsets.push_back(subset);

            std::cout << "  メッシュ " << m << " \"" << mesh->mName.C_Str() << "\": 頂点 " << mesh->mNumVertices
                << ", 三角形 " << subset.indexCount / 3 << ", 材質 " << mesh->mMaterialIndex
                << (mesh->HasTextureCoords(0) ? "" : " [UV なし]") << "\n";
        }

        if (vertices.empty() || indices.empty() || subsets.empty())
        {
            std::cerr << "[エラー] 三角形が 1 つも無い\n";
            return 1;
        }

        // 書き出し
        std::ofstream out(opt.output, std::ios::binary);
        if (!out)
        {
            std::cerr << "[エラー] 書き込めない: " << opt.output.string() << "\n";
            return 1;
        }
        const auto writeU32 = [&out](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), sizeof(v)); };

        writeU32(static_cast<uint32_t>(vertices.size()));
        writeU32(static_cast<uint32_t>(indices.size()));
        writeU32(static_cast<uint32_t>(textures.size()));
        writeU32(static_cast<uint32_t>(subsets.size()));
        for (const std::string& t : textures)
        {
            writeU32(static_cast<uint32_t>(t.size()));
            out.write(t.data(), static_cast<std::streamsize>(t.size()));
        }
        out.write(reinterpret_cast<const char*>(subsets.data()), static_cast<std::streamsize>(subsets.size() * sizeof(Subset)));
        out.write(reinterpret_cast<const char*>(vertices.data()), static_cast<std::streamsize>(vertices.size() * sizeof(Vertex)));
        out.write(reinterpret_cast<const char*>(indices.data()), static_cast<std::streamsize>(indices.size() * sizeof(uint32_t)));
        if (!out)
        {
            std::cerr << "[エラー] 書き込みに失敗した\n";
            return 1;
        }

        std::cout << "書き出した: " << opt.output.string() << "\n"
            << "  頂点 " << vertices.size() << ", インデックス " << indices.size()
            << ", 材質 " << textures.size() << ", 区切り " << subsets.size() << "\n";
        for (size_t i = 0; i < textures.size(); i++)
        {
            std::cout << "  材質 " << i << ": " << (textures[i].empty() ? "(テクスチャなし→白)" : textures[i]) << "\n";
        }
        return 0;
    }

    // 既存の .mymesh の中身を表示する（ゲームと同じ検査つき）
    int Info(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            std::cerr << "[エラー] 開けない: " << path.string() << "\n";
            return 1;
        }
        std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        size_t pos = 0;
        const auto read = [&](void* dst, size_t n) -> bool
            {
                if (n > data.size() - pos) return false;
                std::memcpy(dst, data.data() + pos, n);
                pos += n;
                return true;
            };

        uint32_t counts[4]{};
        if (!read(counts, sizeof(counts)))
        {
            std::cerr << "[エラー] ヘッダーが足りない\n";
            return 1;
        }
        std::cout << "頂点 " << counts[0] << ", インデックス " << counts[1]
            << ", 材質 " << counts[2] << ", 区切り " << counts[3] << "\n";
        for (uint32_t i = 0; i < counts[2]; i++)
        {
            uint32_t len = 0;
            if (!read(&len, 4) || len > MAX_TEXTURE_PATH_LENGTH || len > data.size() - pos)
            {
                std::cerr << "[エラー] 材質 " << i << " が壊れている\n";
                return 1;
            }
            std::cout << "  材質 " << i << ": " << std::string(data.data() + pos, len) << "\n";
            pos += len;
        }
        std::vector<Subset> subsets(counts[3]);
        if (!read(subsets.data(), subsets.size() * sizeof(Subset)))
        {
            std::cerr << "[エラー] 区切りが足りない\n";
            return 1;
        }
        for (size_t i = 0; i < subsets.size(); i++)
        {
            std::cout << "  区切り " << i << ": 材質 " << subsets[i].materialIndex
                << ", 開始 " << subsets[i].indexStart << ", 数 " << subsets[i].indexCount << "\n";
        }
        const size_t expect = size_t(counts[0]) * sizeof(Vertex) + size_t(counts[1]) * 4;
        if (data.size() - pos != expect)
        {
            std::cerr << "[エラー] 残りの大きさが数と合わない（ゲームでは読めない）\n";
            return 1;
        }

        std::vector<Vertex> vertices(counts[0]);
        read(vertices.data(), expect - size_t(counts[1]) * 4);
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (const Vertex& v : vertices)
        {
            for (int k = 0; k < 3; k++)
            {
                lo[k] = std::min(lo[k], v.pos[k]);
                hi[k] = std::max(hi[k], v.pos[k]);
            }
        }
        std::cout << "  範囲: (" << lo[0] << ", " << lo[1] << ", " << lo[2] << ") - ("
            << hi[0] << ", " << hi[1] << ", " << hi[2] << ")\n"
            << "OK: ゲームで読める形\n";
        return 0;
    }
}

int main(int argc, char** argv)
{
#ifdef _WIN32
    // 日本語の表示が化けないように
    system("chcp 65001 > nul");
#endif
    if (argc < 2)
    {
        PrintUsage();
        return 1;
    }

    const std::string first = argv[1];
    if (first == "--info")
    {
        if (argc < 3)
        {
            PrintUsage();
            return 1;
        }
        return Info(fs::u8path(argv[2]));
    }

    Options opt;
    for (int i = 1; i < argc; i++)
    {
        const std::string a = argv[i];
        if (a == "--bake") opt.bake = true;
        else if (a == "--no-join") opt.join = false;
        else if (a == "--scale" && i + 1 < argc) opt.scale = std::stof(argv[++i]);
        else if (a == "-h" || a == "--help")
        {
            PrintUsage();
            return 0;
        }
        else if (opt.input.empty()) opt.input = fs::u8path(a);
        else if (opt.output.empty()) opt.output = fs::u8path(a);
        else
        {
            std::cerr << "[エラー] 知らない引数: " << a << "\n";
            return 1;
        }
    }
    if (opt.input.empty())
    {
        PrintUsage();
        return 1;
    }
    if (opt.output.empty())
    {
        opt.output = opt.input;
        opt.output.replace_extension(".mymesh");
    }

    std::cout << "変換: " << opt.input.string() << "\n";
    return Convert(opt);
}
