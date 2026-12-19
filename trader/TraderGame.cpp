#include "TraderGame.h"
#include <algorithm>

// 卡片與大買家（自己設計的數值）
// 每種貨用同一組「樣式」：cost 的第 k 格 = 往後數第 k 種貨要付幾個（第 0 格 = 自己那種）
// 例如煤的店 [0,1,1,1,1] → 咖啡、玉米、棉花、茶葉各 1 個
namespace {
struct Pattern {
    int points;
    int cost[GOODS];
};
// 倉庫：便宜、幾乎沒有分數（每種貨 8 張，共 40 張）
const Pattern TIER1[] = {
    {0, {0, 1, 1, 1, 1}}, {0, {0, 1, 2, 1, 1}}, {0, {0, 2, 2, 0, 1}}, {0, {0, 0, 0, 3, 0}},
    {0, {0, 0, 2, 1, 0}}, {0, {1, 1, 0, 0, 3}}, {1, {0, 0, 0, 0, 4}}, {0, {0, 2, 1, 0, 2}},
};
// 商行：1～3 分（每種 6 張，共 30 張）
const Pattern TIER2[] = {
    {1, {0, 2, 2, 3, 0}}, {1, {2, 0, 3, 0, 3}}, {2, {0, 1, 4, 2, 0}},
    {2, {0, 0, 5, 0, 0}}, {2, {0, 0, 0, 5, 3}}, {3, {6, 0, 0, 0, 0}},
};
// 輪船公司／鐵路：3～5 分（每種 4 張，共 20 張）
const Pattern TIER3[] = {
    {3, {0, 3, 3, 5, 3}}, {4, {0, 7, 0, 0, 0}}, {4, {3, 6, 3, 0, 0}}, {5, {3, 7, 0, 0, 0}},
};
}  // namespace

TraderGame::TraderGame(int players, unsigned seed) : players(std::clamp(players, 2, MAX_PLAYERS)), rng(seed) {
    p.resize(this->players);
    int perKind = this->players == 2 ? 4 : (this->players == 3 ? 5 : 7);
    for (int g = 0; g < GOODS; ++g) bank[g] = perKind;
    bank[SILVER] = 5;
    buildDecks();
    buildBuyers();
}

void TraderGame::buildDecks() {
    int id = 0;
    auto add = [&](int tier, const Pattern* pats, int n) {
        for (int g = 0; g < GOODS; ++g)
            for (int k = 0; k < n; ++k) {
                ShopCard c;
                c.id = id++;
                c.tier = tier;
                c.bonus = g;
                c.points = pats[k].points;
                for (int j = 0; j < GOODS; ++j) c.cost[(g + j) % GOODS] = pats[k].cost[j];
                deck[tier].push_back(c);
            }
        std::shuffle(deck[tier].begin(), deck[tier].end(), rng);
    };
    add(0, TIER1, 8);
    add(1, TIER2, 6);
    add(2, TIER3, 4);
    for (int t = 0; t < TIERS; ++t)
        for (int s = 0; s < MARKET; ++s) refill(t, s);
}

void TraderGame::buildBuyers() {
    // 10 位大買家：要兩種貨各 4 家店，或三種貨各 3 家店；每局隨機請「人數 + 1」位來
    std::vector<Buyer> all;
    for (int g = 0; g < GOODS; ++g) {
        Buyer a, b;
        a.id = g;
        a.need[g] = 4;
        a.need[(g + 1) % GOODS] = 4;
        b.id = GOODS + g;
        b.need[g] = 3;
        b.need[(g + 2) % GOODS] = 3;
        b.need[(g + 3) % GOODS] = 3;
        all.push_back(a);
        all.push_back(b);
    }
    std::shuffle(all.begin(), all.end(), rng);
    buyers.assign(all.begin(), all.begin() + players + 1);
}

void TraderGame::refill(int tier, int slot) {
    if (deck[tier].empty()) { market[tier][slot] = ShopCard{}; return; }
    market[tier][slot] = deck[tier].back();
    deck[tier].pop_back();
}

// ----- 合法性 -----
int TraderGame::goodsAvailable() const {
    int n = 0;
    for (int g = 0; g < GOODS; ++g) n += bank[g] > 0;
    return n;
}

bool TraderGame::canTakeDifferent(const std::vector<int>& goods) const {
    if (over || needDiscard() || goods.empty() || goods.size() > 3) return false;
    for (size_t i = 0; i < goods.size(); ++i) {
        int g = goods[i];
        if (g < 0 || g >= GOODS || bank[g] <= 0) return false;
        for (size_t j = 0; j < i; ++j)
            if (goods[j] == g) return false;   // 要不同種
    }
    return (int)goods.size() == std::min(3, goodsAvailable());   // 能拿三種就要拿三種
}

bool TraderGame::canReserve(int tier, int slot) const {
    if (over || needDiscard() || tier < 0 || tier >= TIERS || (int)p[current].reserved.size() >= MAX_RESERVED) return false;
    if (slot < 0) return !deck[tier].empty();
    return slot < MARKET && !market[tier][slot].empty();
}

bool TraderGame::canAfford(int player, const ShopCard& c) const {
    if (config::invincible && player == 0) return true;   // 無敵：玩家什麼都買得起
    const TraderPlayer& pl = p[player];
    int silverNeeded = 0;
    for (int g = 0; g < GOODS; ++g) silverNeeded += std::max(0, c.cost[g] - pl.bonus[g] - pl.tokens[g]);
    return silverNeeded <= pl.tokens[SILVER];
}

void TraderGame::payment(int player, const ShopCard& c, std::array<int, TOKEN_KINDS>& out) const {
    const TraderPlayer& pl = p[player];
    out.fill(0);
    if (config::invincible && player == 0) return;        // 無敵：不用付
    for (int g = 0; g < GOODS; ++g) {
        int need = std::max(0, c.cost[g] - pl.bonus[g]);   // 扣掉折扣
        out[g] = std::min(need, pl.tokens[g]);
        out[SILVER] += need - out[g];                       // 不夠的用銀元補
    }
}

bool TraderGame::canBuyMarket(int tier, int slot) const {
    if (over || needDiscard() || tier < 0 || tier >= TIERS || slot < 0 || slot >= MARKET) return false;
    return !market[tier][slot].empty() && canAfford(current, market[tier][slot]);
}

bool TraderGame::canBuyReserved(int idx) const {
    if (over || needDiscard() || idx < 0 || idx >= (int)p[current].reserved.size()) return false;
    return canAfford(current, p[current].reserved[idx]);
}

bool TraderGame::anyLegalMove() const {
    if (goodsAvailable() > 0) return true;
    for (int t = 0; t < TIERS; ++t) {
        if (canReserve(t, -1)) return true;
        for (int s = 0; s < MARKET; ++s)
            if (canReserve(t, s) || canBuyMarket(t, s)) return true;
    }
    for (int i = 0; i < (int)p[current].reserved.size(); ++i)
        if (canBuyReserved(i)) return true;
    return false;
}

bool TraderGame::buyerQualifies(int player, const Buyer& b) const {
    for (int g = 0; g < GOODS; ++g)
        if (p[player].bonus[g] < b.need[g]) return false;
    return true;
}

int TraderGame::winnerIndex() const {
    int best = 0;
    for (int i = 1; i < players; ++i) {
        bool more = p[i].points > p[best].points;
        bool tieFewer = p[i].points == p[best].points && p[i].cards.size() < p[best].cards.size();
        if (more || tieFewer) best = i;
    }
    return best;
}

// ----- 回合 -----
bool TraderGame::perform(TraderAction& a) {
    if (over || !a.canExecute(*this)) return false;
    lastBuyer = lastBuyerPlayer = -1;
    a.execute(*this);
    if (!needDiscard()) finishTurn();   // 貨太多就先停在這裡，等他放回去
    return true;
}

// 回合結束：大買家上門（一回合最多一位）→ 有人到 15 分就進入最後一輪 → 換下一位
void TraderGame::finishTurn() {
    TraderPlayer& me = p[current];
    for (size_t i = 0; i < buyers.size(); ++i)
        if (buyerQualifies(current, buyers[i])) {
            lastBuyer = buyers[i].id;
            lastBuyerPlayer = current;
            me.buyers.push_back(buyers[i]);
            me.points += config::traderBuyer;
            buyers.erase(buyers.begin() + (long)i);
            break;
        }
    if (me.points >= config::traderWinPoints) finalRound = true;
    current = (current + 1) % players;
    if (current == 0) {
        if (finalRound) over = true;   // 每個人走的次數一樣多才結束
        else ++round;
    }
}

// ----- 行動 -----
void TakeDifferentAction::execute(TraderGame& g) {
    for (int k : goods) {
        g.bank[k]--;
        g.p[g.current].tokens[k]++;
    }
}

void TakeTwoAction::execute(TraderGame& g) {
    g.bank[good] -= 2;
    g.p[g.current].tokens[good] += 2;
}

void ReserveAction::execute(TraderGame& g) {
    TraderPlayer& me = g.p[g.current];
    if (slot < 0) {   // 牌堆最上面那張
        me.reserved.push_back(g.deck[tier].back());
        g.deck[tier].pop_back();
    } else {
        me.reserved.push_back(g.market[tier][slot]);
        g.refill(tier, slot);
    }
    if (g.bank[SILVER] > 0) {
        g.bank[SILVER]--;
        me.tokens[SILVER]++;
    }
}

void BuyAction::execute(TraderGame& g) {
    TraderPlayer& me = g.p[g.current];
    ShopCard c = reserved >= 0 ? me.reserved[reserved] : g.market[tier][slot];
    std::array<int, TOKEN_KINDS> pay;
    g.payment(g.current, c, pay);
    for (int k = 0; k < TOKEN_KINDS; ++k) {
        me.tokens[k] -= pay[k];
        g.bank[k] += pay[k];
    }
    me.cards.push_back(c);
    me.bonus[c.bonus]++;
    me.points += c.points;
    if (reserved >= 0) me.reserved.erase(me.reserved.begin() + reserved);
    else g.refill(tier, slot);
}

void DiscardAction::execute(TraderGame& g) {
    g.p[g.current].tokens[kind]--;
    g.bank[kind]++;
}
