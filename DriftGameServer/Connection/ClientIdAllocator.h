/**
 * @file ClientIdAllocator.h
 * @brief クライアントIDの割り当てと衝突解決だけを担当するクラス
 * @details
 * 「希望IDが使用中かチェック → 空いている最小IDを探す」ロジック。
 * ソケットや通信処理に一切依存しない純粋ロジックなので、単体テストが書ける。
 */
#pragma once
#include <cstdint>
#include <vector>
#include <memory>
#include "Connection/TcpSession.h"
#include "Connection/Packet.h"

class ClientIdAllocator {
public:
    /**
     * @brief 希望IDが空いていればそのまま、使用中なら空いている最小IDを返す
     * @param requestedId クライアントが希望するID
     * @param clients 現在の接続クライアント一覧(Join済みのみ判定対象)
     * @param outId 割り当てられたID(成功時のみ有効)
     * @return 割り当てに成功したか(1〜MAX_PLAYERS-1がすべて埋まっていればfalse)
     */
    bool Allocate(uint8_t requestedId,
        const std::vector<std::unique_ptr<TcpSession>>& clients,
        uint8_t& outId) const;

private:
    bool IsIdInUse(uint8_t id, const std::vector<std::unique_ptr<TcpSession>>& clients) const;
};