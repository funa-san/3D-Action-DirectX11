/**
 * @file GraphicsConfig.h
 * @brief ライティングとポストプロセスの設定をJSONへ読み書きするクラス
 * @details
 * 見た目の調整はビルドせずに追い込みたいため、外部ファイル化しています。
 * GameConfigと同様、JSONライブラリへの依存をこのクラス内に隠蔽します。
 */
#pragma once
#include <string>

class GraphicsConfig
{
public:
    /**
     * @brief JSONを読み込み、LightingManagerとPostProcessへ反映する
     * @details ファイルが無い場合は既定値のまま何もしません。
     */
    static void Load(const std::string& path);

    /**
     * @brief 現在の設定をJSONへ書き出す
     * @return 保存に成功したら true
     */
    static bool Save(const std::string& path);
};