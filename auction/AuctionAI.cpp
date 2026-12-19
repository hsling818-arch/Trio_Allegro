#include "AuctionAI.h"
#include <algorithm>
#include <cmath>

std::unique_ptr<AuctionAction> AuctionChoice::makeAction(int player) const {
    switch (kind) {
    case Raise: return std::make_unique<RaiseAction>(player, amount);
    case Sell: return std::make_unique<SellAction>(player, deed);
    default: return std::make_unique<FoldAction>(player);
    }
}

// 買房：要喊多少，還是不跟
//
// 做法：在腦中把「這一輪」玩很多次（別人的底線用猜的），每一種喊法都試試看，
//        挑平均下來最划算的。好玩的喊法不用特別寫，會自己冒出來：
//          - 喊雙數：不跟時退一半（捨去小數），喊 3 和喊 4 退出都是付 2，喊 4 比較不吃虧
//          - 跳著喊：後面還有好幾個人時，先喊高一點把人嚇退，免得輪回來時價錢更難看
namespace {
const float DEED_VALUE = 0.5f;   // 房子每大 1 號，大約多值 0.5 萬（支票 0～15 萬 ÷ 30 號）

// 某個人這一輪大概願意喊到多少：桌上的房子差越多越敢喊，但錢要留給後面幾輪
float bidLimit(const AuctionGame& g, int who) {
    int roundsLeft = g.rounds - g.round + 1;
    float worth = (g.table.back() - g.table.front()) * DEED_VALUE;
    float budget = g.p[who].coins * 2.2f / std::max(1, roundsLeft);
    return std::min(worth, budget);
}

// 在腦中把這一輪喊完，回傳我賺多少（房子的價值 - 付的錢）
//   first：我現在喊多少；myLimit：之後最多再跟到多少；limit：猜的別人底線
float playOut(const AuctionGame& g, int me, int first, float myLimit, const std::vector<float>& limit, float coinValue) {
    int bid[AUCTION_MAX];
    bool out[AUCTION_MAX];
    for (int i = 0; i < g.players; ++i) { bid[i] = g.p[i].bid; out[i] = g.p[i].out; }
    bid[me] = first;
    int high = first, low = 0, left = (int)g.table.size(), who = me;   // low：桌上剩下最小的是第幾張
    while (left > 1) {
        do who = (who + 1) % g.players;
        while (out[who]);
        float lim = who == me ? myLimit : limit[who];
        int next = high + 1;
        if (next <= lim && next <= g.p[who].coins) {
            if (next % 2 == 1 && next + 1 <= lim && next + 1 <= g.p[who].coins) ++next;   // 喊雙數比較不吃虧
            bid[who] = high = next;
            continue;
        }
        if (who == me) return g.table[low] * DEED_VALUE - coinValue * (bid[me] - g.refundOf(bid[me]));
        out[who] = true;   // 不跟：拿走最小的那張
        ++low;
        --left;
    }
    return g.table[low] * DEED_VALUE - coinValue * bid[me];   // 只剩我：付全額
}
}  // namespace

AuctionChoice planAuctionBid(const AuctionGame& g, int me, int difficulty, std::mt19937& rng) {
    std::uniform_real_distribution<float> U(-1.f, 1.f);
    const AuctionPlayer& pl = g.p[me];
    AuctionChoice c;
    c.kind = AuctionChoice::Fold;
    const int next = g.minRaise();
    if (g.table.empty() || next > pl.coins) return c;

    // 簡單：憑感覺。底線忽高忽低，喊的時候也隨便多喊一點
    if (difficulty == 0) {
        float limit = std::min((g.table.back() - g.table.front()) * 0.6f, (float)pl.coins) + U(rng) * 3;
        if (next > limit + 0.5f) return c;
        c.kind = AuctionChoice::Raise;
        c.amount = std::min(pl.coins, next + std::uniform_int_distribution<int>(0, 2)(rng));
        return c;
    }

    // 普通、困難：先猜好「別人的底線」，每種喊法都面對同一批對手，比較才公平
    const int sims = difficulty == 2 ? 240 : 40;
    // 1 枚金幣在最後一輪就值 1 萬；越早花掉越可惜，因為之後會沒本錢搶房子（1.1 是讓新舊 AI 對打幾千局試出來的）
    const float coinValue = 1.f + 1.1f * (g.rounds - g.round) / g.rounds;
    std::vector<std::vector<float>> guesses(sims, std::vector<float>(g.players, 0.f));
    for (auto& limit : guesses)
        for (int q = 0; q < g.players; ++q)
            limit[q] = 0.85f * bidLimit(g, q) * (1.f + 0.5f * U(rng)) + U(rng);

    // 不跟：拿最小的那張，付一半
    float best = g.table.front() * DEED_VALUE - coinValue * (pl.bid - g.refundOf(pl.bid));
    const float noise = difficulty == 2 ? 0.05f : 2.f;   // 普通：判斷會有誤差，困難幾乎沒有
    const float mine = bidLimit(g, me);
    for (int amount = next; amount <= pl.coins; ++amount) {
        // 喊了這個價之後，輪回來時有兩種打算：到此為止，或是再跟到自己的底線
        for (float myLimit : {0.f, mine}) {
            if (myLimit > 0 && myLimit <= amount) continue;
            float sum = 0;
            for (auto& limit : guesses) sum += playOut(g, me, amount, myLimit, limit, coinValue);
            float value = sum / sims + U(rng) * noise;
            if (value > best) {
                best = value;
                c.kind = AuctionChoice::Raise;
                c.amount = amount;
            }
        }
    }
    return c;
}

// ----- 賣房：出哪張 -----
AuctionChoice planAuctionSale(const AuctionGame& g, int me, int difficulty, std::mt19937& rng) {
    const auto& mine = g.p[me].deeds;
    AuctionChoice c;
    c.kind = AuctionChoice::Sell;
    c.deed = mine.empty() ? -1 : mine.front();
    if (mine.size() <= 1) return c;

    std::uniform_real_distribution<float> U(0.f, 1.f);
    if (difficulty == 0 && U(rng) < 0.35f) {    // 簡單：常常隨便出
        c.deed = mine[std::uniform_int_distribution<int>(0, (int)mine.size() - 1)(rng)];
        return c;
    }

    // 模擬很多次：別人從自己的房子裡隨機出一張，看我出 d 號時拿到哪張支票
    int sims = difficulty == 2 ? 300 : 120;
    int roundsLeft = g.rounds - g.round + 1;
    float best = -1e9f;
    for (int d : mine) {
        float sum = 0;
        for (int s = 0; s < sims; ++s) {
            int rank = 0;   // 有幾個人出得比我大
            for (int q = 0; q < g.players; ++q) {
                if (q == me || g.p[q].deeds.empty()) continue;
                const auto& h = g.p[q].deeds;
                int other = h[std::uniform_int_distribution<int>(0, (int)h.size() - 1)(rng)];
                if (other > d) ++rank;
            }
            sum += g.table[g.players - 1 - rank];
        }
        float expect = sum / sims;
        // 用掉好房子的代價：後面還有幾輪，好房子就還能換更大張的支票
        float cost = roundsLeft > 1 ? d * 0.18f : 0;
        float v = expect - cost + (difficulty == 0 ? U(rng) * 3 : U(rng) * 0.3f);
        if (v > best) { best = v; c.deed = d; }
    }
    return c;
}
