#include "AuctionGame.h"
#include <algorithm>
#include "../core/Config.h"

// ----- 開局：洗牌、依人數拿掉幾張、發金幣 -----
AuctionGame::AuctionGame(int n, unsigned seed) : players(n), rng(seed) {
    p.resize(players);
    int coins = players <= 4 ? config::auctionCoinsFew : config::auctionCoinsMany;
    for (auto& pl : p) pl.coins = coins;

    for (int v = 1; v <= DEED_TOP; ++v) deedDeck.push_back(v);
    chequeDeck = {0, 0};                         // 支票：兩張 0，2～15 萬各兩張
    for (int v = 2; v <= 15; ++v) { chequeDeck.push_back(v); chequeDeck.push_back(v); }
    std::shuffle(deedDeck.begin(), deedDeck.end(), rng);
    std::shuffle(chequeDeck.begin(), chequeDeck.end(), rng);

    // 牌數要剛好被人數整除：3 人用 24 張、4 人用 28 張、5～6 人用 30 張
    int use = players == 3 ? 24 : players == 4 ? 28 : 30;
    deedDeck.resize(use);
    chequeDeck.resize(use);
    rounds = use / players;

    current = 0;                                 // 第一輪由你先喊
    startBuyingRound();
}

// ----- 查詢 -----
int AuctionGame::highBid() const {
    int h = 0;
    for (auto& pl : p) h = std::max(h, pl.bid);
    return h;
}
int AuctionGame::highBidder() const {
    int who = -1, h = 0;
    for (int i = 0; i < players; ++i)
        if (p[i].bid > h) { h = p[i].bid; who = i; }
    return who;
}
int AuctionGame::activeCount() const {
    int n = 0;
    for (auto& pl : p) n += pl.out ? 0 : 1;
    return n;
}
bool AuctionGame::canRaise(int player, int amount) const {
    return stage == Buying && player == current && !p[player].out && amount > highBid() && amount <= p[player].coins;
}
bool AuctionGame::canSell(int player, int deed) const {
    if (stage != Selling || p[player].selling >= 0) return false;
    auto& d = p[player].deeds;
    return std::find(d.begin(), d.end(), deed) != d.end();
}
int AuctionGame::winnerIndex() const {
    int w = 0;
    for (int i = 1; i < players; ++i) {
        const AuctionPlayer &a = p[i], &b = p[w];
        if (a.total() > b.total() || (a.total() == b.total() && a.coins > b.coins)) w = i;
    }
    return w;
}

bool AuctionGame::perform(AuctionAction& a) {
    if (over() || !a.canExecute(*this)) return false;
    lastTakes.clear();
    lastSales.clear();
    roundEnded = false;
    a.execute(*this);
    return true;
}

// ----- 上半場：買房 -----
void AuctionGame::startBuyingRound() {
    table.assign(deedDeck.end() - players, deedDeck.end());
    deedDeck.resize(deedDeck.size() - players);
    std::sort(table.begin(), table.end());
    for (auto& pl : p) { pl.bid = 0; pl.out = false; }
}

void AuctionGame::nextBidder() {
    do current = (current + 1) % players;
    while (p[current].out);
}

void AuctionGame::raise(int player, int amount) {
    p[player].bid = amount;
    nextBidder();
}

// 不跟了：拿最小的那張、拿回一半；只剩一個人時，他付全額拿最後一張
void AuctionGame::pass(int player) {
    auto take = [this](int who, bool full) {
        AuctionPlayer& pl = p[who];
        int paid = full ? pl.bid : pl.bid - refundOf(pl.bid);
        if (config::invincible && who == 0) paid = 0;   // 無敵：玩家買房不用錢
        lastTakes.push_back({who, table.front(), paid, pl.bid - paid});
        pl.coins -= paid;
        pl.deeds.push_back(table.front());
        std::sort(pl.deeds.begin(), pl.deeds.end());
        table.erase(table.begin());
        pl.bid = 0;
        pl.out = true;
    };
    take(player, false);
    if (activeCount() > 1) {
        nextBidder();
        return;
    }
    // 只剩一個人：他得標
    int last = 0;
    for (int i = 0; i < players; ++i)
        if (!p[i].out) last = i;
    take(last, true);
    roundEnded = true;
    current = last;                              // 拿到最大那張的人，下一輪先喊
    if (deedDeck.empty()) {                      // 房子賣完了：進入下半場
        stage = Selling;
        round = 1;
        startSellingRound();
    } else {
        ++round;
        startBuyingRound();
    }
}

// ----- 下半場：賣房（大家同時出牌） -----
void AuctionGame::startSellingRound() {
    table.assign(chequeDeck.end() - players, chequeDeck.end());
    chequeDeck.resize(chequeDeck.size() - players);
    std::sort(table.begin(), table.end());
    for (auto& pl : p) pl.selling = -1;
}

void AuctionGame::sell(int player, int deed) {
    p[player].selling = deed;
    for (auto& pl : p)
        if (pl.selling < 0) return;              // 還有人沒選
    resolveSales();
}

// 全部翻開：房子號碼越大，拿越大張的支票
void AuctionGame::resolveSales() {
    std::vector<int> order;
    for (int i = 0; i < players; ++i) order.push_back(i);
    std::sort(order.begin(), order.end(), [this](int a, int b) { return p[a].selling > p[b].selling; });
    for (int k = 0; k < players; ++k) {
        AuctionPlayer& pl = p[order[k]];
        int cheque = table[players - 1 - k];
        lastSales.push_back({order[k], pl.selling, cheque});
        pl.cheques.push_back(cheque);
        pl.deeds.erase(std::find(pl.deeds.begin(), pl.deeds.end(), pl.selling));
        pl.selling = -1;
    }
    table.clear();
    roundEnded = true;
    if (chequeDeck.empty()) {
        stage = Done;
    } else {
        ++round;
        startSellingRound();
    }
}
