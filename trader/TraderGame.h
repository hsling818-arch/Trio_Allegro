#ifndef TRADERGAME_H
#define TRADERGAME_H

#include <array>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "../core/Config.h"

// 期貨商人：規則（不碰 Allegro，規則與畫面分開）
//
// 桌上有五種貨（棉花、茶葉、煤、咖啡、玉米）的籌碼，和萬用的銀元。
// 輪到你時做一件事：
//    1. 進貨：拿三種不同的貨各 1 個；或同一種拿 2 個（那種要還剩 4 個以上）
//    2. 簽約：把一張卡收到手上預留（最多 3 張），同時拿 1 個銀元
//    3. 開業：付貨買下一張卡。卡片永遠讓你某種貨少付 1 個，有的還有聲望分數
// 手上的貨最多 10 個，超過要放回去。
// 某人的卡湊到「洋行大買家」的條件，大買家會上門（+3 分）。
// 有人到 15 分：這一輪走完就結束，分數最高的人贏（同分：買的卡少的贏）。

const int GOODS = 5;             // 0 棉花 1 茶葉 2 煤 3 咖啡 4 玉米
const int SILVER = 5;            // 籌碼的第 6 種：銀元（萬用）
const int TOKEN_KINDS = 6;
const int TIERS = 3;             // 0 倉庫 1 商行 2 輪船公司／鐵路
const int MARKET = 4;            // 每層翻開幾張
const int MAX_PLAYERS = 4;
const int MAX_RESERVED = 3;

inline const char* goodName(int g) {
    static const char* n[TOKEN_KINDS] = {"棉花", "茶葉", "煤", "咖啡", "玉米", "銀元"};
    return n[g];
}
inline const char* tierName(int t) {
    static const char* n[TIERS] = {"倉庫", "商行", "輪船公司"};
    return n[t];
}

// ---- 一張卡：開了這家店，以後買東西時 bonus 那種貨少付 1 個 ----
struct ShopCard {
    int id = -1;                 // -1 = 這個位置空著
    int tier = 0;
    int bonus = 0;               // 永久折扣的貨
    int points = 0;              // 聲望分數
    std::array<int, GOODS> cost{};
    bool empty() const { return id < 0; }
};

// ---- 洋行大買家：你的卡（折扣）湊到 need，他就上門 ----
struct Buyer {
    int id = -1;
    std::array<int, GOODS> need{};
};

struct TraderPlayer {
    std::array<int, TOKEN_KINDS> tokens{};   // 手上的籌碼
    std::array<int, GOODS> bonus{};          // 每種貨的永久折扣（= 開了幾家那種貨的店）
    std::vector<ShopCard> cards;                 // 開業的卡
    std::vector<ShopCard> reserved;              // 簽約預留的卡
    std::vector<Buyer> buyers;               // 上門的大買家
    int points = 0;
    int tokenCount() const {
        int n = 0;
        for (int k : tokens) n += k;
        return n;
    }
};

class TraderAction;

class TraderGame {
public:
    TraderGame(int players, unsigned seed);

    int players;
    int current = 0;                         // 輪到誰（0 = 你）
    int round = 1;
    bool over = false;
    bool finalRound = false;                 // 有人到 15 分了：這一輪走完就結束
    std::array<int, TOKEN_KINDS> bank{};     // 桌上的籌碼
    std::vector<ShopCard> deck[TIERS];           // 牌堆（最上面在 back）
    ShopCard market[TIERS][MARKET];              // 翻開的卡
    std::vector<Buyer> buyers;               // 桌上還沒被請走的大買家
    std::vector<TraderPlayer> p;

    // ---- 行動 ----
    bool perform(TraderAction& a);           // 合法才執行；回合結束時檢查大買家、換下一位
    bool needDiscard() const { return p[current].tokenCount() > config::traderHandLimit; }   // 貨太多：要先放回去
    int lastBuyer = -1;                      // 剛剛上門的大買家（畫面要演），沒有 = -1
    int lastBuyerPlayer = -1;

    // ---- 合法性與計算 ----
    int goodsAvailable() const;              // 桌上還有幾種貨（進貨三種不同時用）
    bool canTakeDifferent(const std::vector<int>& goods) const;
    bool canTakeTwo(int g) const { return !over && !needDiscard() && g >= 0 && g < GOODS && bank[g] >= 4; }
    bool canReserve(int tier, int slot) const;   // slot = -1：牌堆最上面那張（看不到）
    bool canBuyMarket(int tier, int slot) const;
    bool canBuyReserved(int idx) const;
    bool canAfford(int player, const ShopCard& c) const;
    // 買這張要付什麼：先用同種的貨，不夠的用銀元（out[SILVER] = 銀元）
    void payment(int player, const ShopCard& c, std::array<int, TOKEN_KINDS>& out) const;
    bool anyLegalMove() const;               // 完全沒事可做時才可以「跳過」
    bool buyerQualifies(int player, const Buyer& b) const;
    int winnerIndex() const;

    // 給行動用的
    void refill(int tier, int slot);
    void finishTurn();

private:
    std::mt19937 rng;
    void buildDecks();
    void buildBuyers();
};

// TraderAction：玩家的一個行動（多型）
// TraderGame::perform(a) 只呼叫 canExecute / execute，不用知道是哪一種
class TraderAction {
public:
    virtual ~TraderAction() = default;
    virtual bool canExecute(const TraderGame& g) const = 0;
    virtual void execute(TraderGame& g) = 0;
};

class TakeDifferentAction : public TraderAction {   // 1a. 進貨：三種不同的各 1 個
public:
    explicit TakeDifferentAction(std::vector<int> goods) : goods(std::move(goods)) {}
    bool canExecute(const TraderGame& g) const override { return g.canTakeDifferent(goods); }
    void execute(TraderGame& g) override;
    std::vector<int> goods;
};

class TakeTwoAction : public TraderAction {         // 1b. 進貨：同一種 2 個
public:
    explicit TakeTwoAction(int good) : good(good) {}
    bool canExecute(const TraderGame& g) const override { return g.canTakeTwo(good); }
    void execute(TraderGame& g) override;
    int good;
};

class ReserveAction : public TraderAction {         // 2. 簽約：預留一張卡 + 1 個銀元
public:
    ReserveAction(int tier, int slot) : tier(tier), slot(slot) {}
    bool canExecute(const TraderGame& g) const override { return g.canReserve(tier, slot); }
    void execute(TraderGame& g) override;
    int tier, slot;
};

class BuyAction : public TraderAction {             // 3. 開業：買下桌上（tier, slot）或手上預留的第 reserved 張
public:
    BuyAction(int tier, int slot, int reserved) : tier(tier), slot(slot), reserved(reserved) {}
    bool canExecute(const TraderGame& g) const override { return reserved >= 0 ? g.canBuyReserved(reserved) : g.canBuyMarket(tier, slot); }
    void execute(TraderGame& g) override;
    int tier, slot, reserved;
};

class DiscardAction : public TraderAction {         // 貨超過 10 個：放回一個
public:
    explicit DiscardAction(int kind) : kind(kind) {}
    bool canExecute(const TraderGame& g) const override { return g.needDiscard() && kind >= 0 && kind < TOKEN_KINDS && g.p[g.current].tokens[kind] > 0; }
    void execute(TraderGame& g) override;
    int kind;
};

class PassAction : public TraderAction {            // 完全沒事可做（很少見）
public:
    bool canExecute(const TraderGame& g) const override { return !g.over && !g.needDiscard() && !g.anyLegalMove(); }
    void execute(TraderGame&) override {}
};

#endif
