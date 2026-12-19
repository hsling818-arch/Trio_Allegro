#ifndef AUCTIONAI_H
#define AUCTIONAI_H

#include <memory>
#include <random>
#include "AuctionGame.h"

// 電腦玩家
//
// 買房：桌上最大和最小那張差越多，越值得加價搶好房子；
//        心裡有個「最多出到多少」（還要留錢給之後幾輪），超過就不跟了
// 賣房：大家買到的房子都是公開的，所以可以「模擬」別人可能出哪張，
//        算出每張房子大概換得到多少錢，再扣掉「用掉好房子」的代價
//
// 難度只改「多理性」：雜訊大小、模擬幾次、會不會留錢
struct AuctionChoice {
    enum Kind { Raise, Fold, Sell } kind = Fold;
    int amount = 0;   // Raise：喊到多少
    int deed = -1;    // Sell：出哪張

    std::unique_ptr<AuctionAction> makeAction(int player) const;
};

// difficulty：0 簡單、1 普通、2 困難
AuctionChoice planAuctionBid(const AuctionGame& g, int player, int difficulty, std::mt19937& rng);
AuctionChoice planAuctionSale(const AuctionGame& g, int player, int difficulty, std::mt19937& rng);

#endif
