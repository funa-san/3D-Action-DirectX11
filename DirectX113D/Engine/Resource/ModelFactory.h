/**
 * @file ModelFactory.h
 * @brief モデルデータの重複読み込みを防ぐためのファクトリークラス
 * @details
 * Flyweightパターンを採用し、同じファイルパスのモデルが要求された場合は
 * メモリ上の既存データ（ModelType）のポインタを返すことで、メモリ使用量とロード時間を最小化します。
 */
#pragma once
#include <unordered_map>
#include <string>
#include <memory>
#include "Engine/Resource/ModelType.h"

class ModelFactory
{
private:
    ModelFactory() = default;
    ~ModelFactory() = default;

    // シングルトンのためコピー・代入を禁止
    ModelFactory(const ModelFactory&) = delete;
    ModelFactory& operator=(const ModelFactory&) = delete;

    // 文字列キーの検索を劇的に高速化
    std::unordered_map<std::string, std::unique_ptr<ModelType>> m_types;

public:
    /**
     * @brief ファクトリーのシングルトンインスタンスを取得する
     */
    static ModelFactory& Instance();

    /**
     * @brief 指定されたファイルパスのモデルを取得（未ロードなら生成）して返す
     * @param device DirectX11デバイス
     * @param filepath モデルファイルのパス（"#Plane..." のような特殊指定も可能）
     * @return ModelType* ロード済みモデルデータのラッパーポインタ
     */
    ModelType* GetType(ID3D11Device* device, const std::string& filepath);
};