#include "TraderAI.h"
#include <algorithm>
#include <cmath>

std::unique_ptr<TraderAction> TraderChoice::makeAction() const {
    switch (kind) {
    case TakeDiff: return std::make_unique<TakeDifferentAction>(goods);
    case TakeTwo: return std::make_unique<TakeTwoAction>(goods.empty() ? -1 : goods[0]);
    case Reserve: return std::make_unique<ReserveAction>(tier, slot);
    case Buy: return std::make_unique<BuyAction>(tier, slot, reserved);
    case Discard: return std::make_unique<DiscardAction>(goods.empty() ? -1 : goods[0]);
    default: return std::make_unique<PassAction>();
    }
}

namespace {
// 一張「可以努力的卡」：桌上的（tier, slot）或手上預留的（reserved）
struct Target {
    int tier = -1, slot = -1, reserved = -1;
    ShopCard card;
    double value = 0;             // 這張卡值多少
    int shortBy = 0;              // 還差幾個籌碼（銀元已經算進去）
    std::array<int, GOODS> lack{};   // 每種貨還差幾個
    double score = 0;             // 價值 ÷ 還要幾回合
};

// 還差多少：扣掉折扣和手上的貨，再用銀元補
int shortfall(const TraderGame& g, int me, const ShopCard& c, std::array<int, GOODS>& lack) {
    const TraderPlayer& pl = g.p[me];
    int total = 0;
    for (int k = 0; k < GOODS; ++k) {
        lack[k] = std::max(0, c.cost[k] - pl.bonus[k] - pl.tokens[k]);
        total += lack[k];
    }
    return std::max(0, total - pl.tokens[SILVER]);
}

// 多一家某種貨的店（折扣）有多好用
double bonusWorth(const TraderGame& g, int me, int good, bool thinkBuyers) {
    const TraderPlayer& pl = g.p[me];
    double w = 0;
    for (int t = 0; t < TIERS; ++t)
        for (int s = 0; s < MARKET; ++s) {
            const ShopCard& c = g.market[t][s];
            if (!c.empty() && c.cost[good] > pl.bonus[good]) w += 0.1 * (1 + c.points * 0.4);
        }
    for (const ShopCard& c : pl.reserved)
        if (c.cost[good] > pl.bonus[good]) w += 0.3 * (1 + c.points * 0.3);
    if (thinkBuyers)
        for (const Buyer& b : g.buyers) {
            if (b.need[good] <= pl.bonus[good]) continue;
            int gap = 0;
            for (int k = 0; k < GOODS; ++k) gap += std::max(0, b.need[k] - pl.bonus[k]);
            w += 1.2 / std::max(1, gap);
        }
    return w * (1.0 - 0.6 * std::min(1.0, pl.points / (double)config::traderWinPoints));   // 越接近終局，折扣越不重要、分數越重要
}

double cardValue(const TraderGame& g, int me, const ShopCard& c, int difficulty) {
    const TraderPlayer& pl = g.p[me];
    double v = c.points + bonusWorth(g, me, c.bonus, difficulty > 0);
    if (difficulty > 0)
        for (const Buyer& b : g.buyers) {   // 會注意買了這張剛好湊到大買家
            if (b.need[c.bonus] <= pl.bonus[c.bonus]) continue;
            int gap = 0;
            for (int k = 0; k < GOODS; ++k) gap += std::max(0, b.need[k] - pl.bonus[k] - (k == c.bonus ? 1 : 0));
            if (gap == 0) v += config::traderBuyer;
        }
    if (pl.points + c.points >= config::traderWinPoints) v += 6;   // 買了就到 15 分
    return v;
}

// 這回合要拿哪幾種貨（目標缺的優先，再來是第二目標缺的、折扣好用的）
std::vector<int> pickGoods(const TraderGame& g, int me, const Target& t1, const Target* t2, int difficulty, std::mt19937& rng) {
    std::uniform_real_distribution<double> u(0, 1);
    double want[GOODS];
    for (int k = 0; k < GOODS; ++k) {
        want[k] = t1.lack[k] * 3.0 + (t2 ? t2->lack[k] * 1.2 : 0) + bonusWorth(g, me, k, difficulty > 0) * 0.3;
        if (difficulty == 0) want[k] += u(rng) * 3;
        if (g.bank[k] <= 0) want[k] = -1e9;
    }
    std::vector<int> order = {0, 1, 2, 3, 4};
    std::sort(order.begin(), order.end(), [&](int a, int b) { return want[a] > want[b]; });
    int n = std::min(3, g.goodsAvailable());
    return std::vector<int>(order.begin(), order.begin() + n);
}
}  // namespace

TraderChoice planTraderAI(const TraderGame& g, int difficulty, std::mt19937& rng) {
    const int me = g.current;
    const TraderPlayer& pl = g.p[me];
    const double noiseSd[3] = {2.5, 1.2, 0.35};    // 越簡單的電腦，判斷越「隨便」
    std::normal_distribution<double> noise(0, noiseSd[std::clamp(difficulty, 0, 2)]);
    TraderChoice ch;

    // ---- 列出所有可以努力的卡，算分數 ----
    std::vector<Target> targets;
    auto consider = [&](int tier, int slot, int reserved, const ShopCard& c) {
        if (c.empty()) return;
        Target t;
        t.tier = tier;
        t.slot = slot;
        t.reserved = reserved;
        t.card = c;
        t.value = cardValue(g, me, c, difficulty);
        t.shortBy = shortfall(g, me, c, t.lack);
        int turns = (t.shortBy + 2) / 3;   // 一回合最多拿 3 個
        if (difficulty > 0) {              // 想得仔細一點：同一種貨一回合最多拿 2 個
            int most = 0;
            for (int k = 0; k < GOODS; ++k) most = std::max(most, t.lack[k]);
            turns = std::max(turns, (std::max(0, most - pl.tokens[SILVER]) + 1) / 2);
        }
        for (int k = 0; k < GOODS; ++k)   // 桌上根本沒有那麼多貨：很難買
            if (t.lack[k] > g.bank[k] + pl.tokens[SILVER]) turns += 3;
        t.score = t.value / (turns + 1) + noise(rng);
        targets.push_back(t);
    };
    for (int t = 0; t < TIERS; ++t)
        for (int s = 0; s < MARKET; ++s) consider(t, s, -1, g.market[t][s]);
    for (int i = 0; i < (int)pl.reserved.size(); ++i) consider(-1, -1, i, pl.reserved[i]);
    std::sort(targets.begin(), targets.end(), [](const Target& a, const Target& b) { return a.score > b.score; });

    // ---- 貨太多：放回最不需要的 ----
    if (g.needDiscard()) {
        int best = -1;
        double worst = 1e9;
        for (int k = 0; k < TOKEN_KINDS; ++k) {
            if (pl.tokens[k] <= 0) continue;
            double need = 0;
            if (k == SILVER) need = 99;   // 銀元最後才放
            else
                for (size_t i = 0; i < std::min<size_t>(2, targets.size()); ++i) need += targets[i].lack[k] * (i == 0 ? 2 : 1);
            need -= pl.tokens[k] * 0.1;
            if (need < worst) { worst = need; best = k; }
        }
        ch.kind = TraderChoice::Discard;
        ch.goods = {best};
        ch.reason = std::string("貨太多，放回") + goodName(best);
        return ch;
    }

    // ---- 1. 開業：目標買得起就買；或有夠好的便宜卡 ----
    const Target* bestBuy = nullptr;
    for (const Target& t : targets) {
        bool ok = t.reserved >= 0 ? g.canBuyReserved(t.reserved) : g.canBuyMarket(t.tier, t.slot);
        const double miss[3] = {0.5, 0.2, 0.0};   // 沒注意到「其實買得起」的機率（越簡單越常）
        if (ok && &t != &targets[0] && std::uniform_real_distribution<double>(0, 1)(rng) < miss[std::clamp(difficulty, 0, 2)]) ok = false;
        if (ok && (!bestBuy || t.value > bestBuy->value)) bestBuy = &t;
    }
    if (bestBuy && (targets.empty() || bestBuy->value >= 0.5 || &targets[0] == bestBuy || bestBuy->card.points > 0)) {
        ch.kind = TraderChoice::Buy;
        ch.tier = bestBuy->tier;
        ch.slot = bestBuy->slot;
        ch.reserved = bestBuy->reserved;
        ch.reason = std::string("開一家") + goodName(bestBuy->card.bonus) + tierName(bestBuy->card.tier);
        return ch;
    }

    // ---- 2. 困難：別人下回合買了這張就到 15 分 → 先簽下來擋住 ----
    bool canReserveAny = (int)pl.reserved.size() < MAX_RESERVED;
    if (difficulty >= 2 && canReserveAny)
        for (int t = TIERS - 1; t >= 0; --t)
            for (int s = 0; s < MARKET; ++s) {
                const ShopCard& c = g.market[t][s];
                if (c.empty() || c.points == 0) continue;
                for (int o = 0; o < g.players; ++o)
                    if (o != me && g.canAfford(o, c) && g.p[o].points + c.points >= config::traderWinPoints && g.p[o].points + c.points > pl.points) {
                        ch.kind = TraderChoice::Reserve;
                        ch.tier = t;
                        ch.slot = s;
                        ch.reason = "搶先簽下別人想要的卡";
                        return ch;
                    }
            }

    const Target* t1 = targets.empty() ? nullptr : &targets[0];
    const Target* t2 = targets.size() > 1 ? &targets[1] : nullptr;

    // ---- 3. 高分目標只差一點點、而且還沒預留：簽約拿銀元 ----
    if (difficulty >= 1 && t1 && t1->reserved < 0 && canReserveAny && t1->card.points >= 3 && t1->shortBy <= 2 && g.bank[SILVER] > 0) {
        ch.kind = TraderChoice::Reserve;
        ch.tier = t1->tier;
        ch.slot = t1->slot;
        ch.reason = std::string("簽下") + tierName(t1->card.tier) + "，再用銀元補";
        return ch;
    }

    // ---- 4. 進貨 ----
    if (difficulty == 0 && g.goodsAvailable() >= 3 && pl.tokenCount() <= config::traderHandLimit - 3 && std::uniform_int_distribution<int>(0, 1)(rng) == 0) {
        std::vector<int> any;   // 簡單的電腦偶爾想都不想，隨便拿三種
        for (int k = 0; k < GOODS; ++k)
            if (g.bank[k] > 0) any.push_back(k);
        std::shuffle(any.begin(), any.end(), rng);
        ch.kind = TraderChoice::TakeDiff;
        ch.goods.assign(any.begin(), any.begin() + 3);
        ch.reason = "隨便進點貨";
        return ch;
    }
    if (t1 && g.goodsAvailable() > 0 && pl.tokenCount() <= config::traderHandLimit - 2) {
        // 同一種拿 2 個：目標缺這種缺很多、其他缺得少
        int two = -1;
        for (int k = 0; k < GOODS; ++k)
            if (t1->lack[k] >= 2 && g.canTakeTwo(k) && (two < 0 || t1->lack[k] > t1->lack[two])) two = k;
        int others = 0;
        for (int k = 0; k < GOODS; ++k)
            if (k != two && t1->lack[k] > 0) others++;
        if (two >= 0 && others <= 1) {
            ch.kind = TraderChoice::TakeTwo;
            ch.goods = {two};
            ch.reason = std::string("進兩箱") + goodName(two);
            return ch;
        }
        ch.kind = TraderChoice::TakeDiff;
        ch.goods = pickGoods(g, me, *t1, t2, difficulty, rng);
        ch.reason = std::string("為了") + tierName(t1->card.tier) + "進貨";
        return ch;
    }

    // ---- 5. 拿不到貨或手上太滿：簽約（預留目標，或從牌堆摸一張）----
    if (canReserveAny) {
        if (t1 && t1->reserved < 0) {
            ch.kind = TraderChoice::Reserve;
            ch.tier = t1->tier;
            ch.slot = t1->slot;
            ch.reason = "簽約預留";
            return ch;
        }
        for (int t = TIERS - 1; t >= 0; --t)
            if (g.canReserve(t, -1)) {
                ch.kind = TraderChoice::Reserve;
                ch.tier = t;
                ch.slot = -1;
                ch.reason = "從牌堆簽一張";
                return ch;
            }
    }
    // ---- 6. 手很滿但還能進貨：照拿（之後放回）----
    if (g.goodsAvailable() > 0 && t1) {
        ch.kind = TraderChoice::TakeDiff;
        ch.goods = pickGoods(g, me, *t1, t2, difficulty, rng);
        ch.reason = "進貨";
        return ch;
    }
    if (bestBuy) {
        ch.kind = TraderChoice::Buy;
        ch.tier = bestBuy->tier;
        ch.slot = bestBuy->slot;
        ch.reserved = bestBuy->reserved;
        ch.reason = "開業";
        return ch;
    }
    for (const Target& t : targets)   // 最後再仔細看一次有沒有買得起的（不會「沒注意到」）
        if (t.reserved >= 0 ? g.canBuyReserved(t.reserved) : g.canBuyMarket(t.tier, t.slot)) {
            ch.kind = TraderChoice::Buy;
            ch.tier = t.tier;
            ch.slot = t.slot;
            ch.reserved = t.reserved;
            ch.reason = "開業";
            return ch;
        }
    ch.kind = TraderChoice::Pass;
    ch.reason = "沒事可做";
    return ch;
}
