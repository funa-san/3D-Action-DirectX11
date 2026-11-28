/**
 * @file OilSync.h
 * @brief オイルの知らせとゲームの型を行き来させる（通信の層。自分の画面とゲームの中の bot で同じものを使う）
 * @details
 * 時刻は、座標の sendTimeMs と同じ ToServerMs でサーバー時刻に直して送る（サーバーは同じ物差しで効いていた時刻か確かめる）。
 * 届いた効き始め・消える時刻は、箱が戻る時刻と同じく1回だけ変換する時刻なので、寄せている途中ではない一番正しい推定で直す
 */
#pragma once
#include "NetworkPacket.h"
#include "Domain/Item/OilEvents.h"

#include <DirectXMath.h>
#include <cstdint>

class ClockSync;

namespace OilSync
{
    /**
     * @brief オイルを置いた知らせを作る
     * @param myId 自分の ID
     * @param placeSeq 自分が付けた番号
     * @param pos 置いた場所
     * @param placeLocalMs 置いたローカル時刻
     * @param clock サーバーとの時計合わせ
     */
    PacketOilPlace MakePlace(uint8_t myId, uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs, const ClockSync& clock);

    /**
     * @brief 届いたオイルをゲームの型にする
     * @param packet 届いた知らせ
     * @param clock サーバーとの時計合わせ
     */
    OilPlacement ToPlacement(const PacketOilPlaced& packet, const ClockSync& clock);

    /**
     * @brief オイルを踏んだ知らせを作る
     * @param myId 自分の ID
     * @param oilId 踏んだオイル
     * @param hitLocalMs 踏んだローカル時刻（物理のステップの時刻）
     * @param clock サーバーとの時計合わせ
     */
    PacketOilHit MakeHit(uint8_t myId, uint16_t oilId, uint32_t hitLocalMs, const ClockSync& clock);
}
