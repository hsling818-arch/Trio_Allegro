#ifndef TRADERAI_H
#define TRADERAI_H

#include <memory>
#include <random>
#include <string>
#include <vector>
#include "TraderGame.h"

// 電腦玩家：先挑一張「目標卡」，再決定這回合怎麼往它前進
//
//   卡的價值   分數 + 它的折扣有多好用（桌上多少卡、大買家需要這種貨）
//   目標       價值 ÷（還要幾回合才買得起 + 1）最高的那張
//   這回合     買得起好卡就開業；不然拿目標最缺的貨；
//              拿不到貨、或高分卡快被別人買走時就簽約
//
// 難度只改「多理性」：在分數上加多少隨機雜訊、會不會搶別人想要的卡
struct TraderChoice {
    enum Kind { TakeDiff, TakeTwo, Reserve, Buy, Discard, Pass } kind = Pass;
    std::vector<int> goods;   // TakeDiff：要拿的貨；TakeTwo / Discard：goods[0]
    int tier = -1, slot = -1, reserved = -1;
    std::string reason;       // 一句話說明（畫面上提示電腦在想什麼）

    std::unique_ptr<TraderAction> makeAction() const;
};

// difficulty：0 簡單、1 普通、2 困難
TraderChoice planTraderAI(const TraderGame& g, int difficulty, std::mt19937& rng);

#endif
