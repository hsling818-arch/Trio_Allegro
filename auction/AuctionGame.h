#ifndef AUCTIONGAME_H
#define AUCTIONGAME_H

#include <memory>
#include <random>
#include <string>
#include <vector>

// 房產拍賣會：規則（完全不碰 Allegro：規則與畫面分開，和其他幾款一樣）
//
// 上半場「買房」：每輪翻開「人數」張房產卡（1～30 號，號碼越大房子越好）。
//    大家輪流加價，或「不跟了」：
//      不跟的人拿走桌上號碼最小的那張，出的錢拿回一半（無條件捨去）
//      最後留下的人付全額，拿走剩下那張（最大的）；下一輪由他先喊
// 下半場「賣房」：每輪翻開「人數」張支票（0～15 萬）。
//    所有人同時蓋一張房產卡，翻開後號碼越大的拿越大張的支票。
// 最後：支票 + 剩下的金幣，總額最多的人贏（同分：金幣多的贏）。

const int AUCTION_MAX = 6;       // 最多 6 人（你 + 5 個電腦）
const int DEED_TOP = 30;         // 房產卡 1～30 號

struct AuctionPlayer {
    int coins = 0;                   // 手上的金幣（1 枚 = 1 萬）
    int bid = 0;                     // 這一輪喊到多少（還沒付）
    bool out = false;                // 這一輪不跟了
    std::vector<int> deeds;          // 買到的房產（由小到大）
    std::vector<int> cheques;        // 賣房拿到的支票
    int selling = -1;                // 賣房時蓋的那張（-1 = 還沒選）
    int chequeTotal() const {
        int s = 0;
        for (int c : cheques) s += c;
        return s;
    }
    int total() const { return coins + chequeTotal(); }
};

class AuctionAction;

class AuctionGame {
public:
    enum Stage { Buying, Selling, Done };

    AuctionGame(int players, unsigned seed);

    int players;
    Stage stage = Buying;
    int current = 0;                 // 買房時輪到誰喊價（0 = 你）
    int round = 1;                   // 這一個階段的第幾輪
    int rounds = 0;                  // 每個階段幾輪（= 牌數 ÷ 人數）
    std::vector<int> deedDeck;       // 還沒翻的房產（最上面在 back）
    std::vector<int> chequeDeck;     // 還沒翻的支票
    std::vector<int> table;          // 桌上翻開的卡（買房：房產；賣房：支票），由小到大
    std::vector<AuctionPlayer> p;

    // ---- 給畫面演動畫用：上一個行動發生了什麼 ----
    struct Take { int player, deed, paid, refund; };   // 某人拿走一張房產（付了多少、拿回多少）
    std::vector<Take> lastTakes;
    struct Sale { int player, deed, cheque; };          // 賣房：誰用哪張換到哪張支票
    std::vector<Sale> lastSales;
    bool roundEnded = false;         // 上一個行動讓這一輪結束了

    bool perform(AuctionAction& a);  // 合法才執行

    // ---- 查詢 ----
    bool over() const { return stage == Done; }
    int highBid() const;             // 目前最高出價
    int highBidder() const;          // 誰出最高（沒人出價 = -1）
    int activeCount() const;         // 這一輪還在喊價的人數
    int minRaise() const { return highBid() + 1; }
    bool canRaise(int player, int amount) const;
    bool canPass(int player) const { return stage == Buying && player == current && !p[player].out; }
    bool canSell(int player, int deed) const;
    int refundOf(int bid) const { return bid / 2; }   // 不跟時拿回一半
    int winnerIndex() const;

    // ---- 給行動用的 ----
    void raise(int player, int amount);
    void pass(int player);
    void sell(int player, int deed);

private:
    std::mt19937 rng;
    void startBuyingRound();
    void startSellingRound();
    void nextBidder();
    void resolveSales();
};

// AuctionAction：一個行動（多型）
// AuctionGame::perform(a) 只呼叫 canExecute / execute，不用知道是哪一種
class AuctionAction {
public:
    explicit AuctionAction(int player) : player(player) {}
    virtual ~AuctionAction() = default;
    virtual bool canExecute(const AuctionGame& g) const = 0;
    virtual void execute(AuctionGame& g) = 0;
    int player;
};

class RaiseAction : public AuctionAction {      // 買房：加價到 amount
public:
    RaiseAction(int player, int amount) : AuctionAction(player), amount(amount) {}
    bool canExecute(const AuctionGame& g) const override { return g.canRaise(player, amount); }
    void execute(AuctionGame& g) override { g.raise(player, amount); }
    int amount;
};

class FoldAction : public AuctionAction {       // 買房：不跟了（拿最小的那張，拿回一半）
public:
    explicit FoldAction(int player) : AuctionAction(player) {}
    bool canExecute(const AuctionGame& g) const override { return g.canPass(player); }
    void execute(AuctionGame& g) override { g.pass(player); }
};

class SellAction : public AuctionAction {       // 賣房：蓋一張房產卡
public:
    SellAction(int player, int deed) : AuctionAction(player), deed(deed) {}
    bool canExecute(const AuctionGame& g) const override { return g.canSell(player, deed); }
    void execute(AuctionGame& g) override { g.sell(player, deed); }
    int deed;
};

#endif
