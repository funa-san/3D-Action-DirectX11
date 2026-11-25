/**
 * @file GameSceneUIEditor.h
 * @brief ゲーム中UIの配置調整を行うImGuiエディタ
 * @details
 * GameSceneUIから「開発時にしか使わない調整機能」を分離したものです。
 * StageEditorUIと同じ方針で、製品の描画ロジックとエディタ機能を切り離しています。
 */
#pragma once

class GameSceneUI;

class GameSceneUIEditor
{
public:
    /**
     * @brief UI調整ウィンドウを描画する
     * @param ui 調整対象のUI（レイアウト値の編集とプレビュー再生の要求を行う）
     */
    void Draw(GameSceneUI& ui);
};