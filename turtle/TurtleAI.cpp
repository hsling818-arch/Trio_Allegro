#include "TurtleAI.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include "../core/Config.h"

std::unique_ptr<TurtleAction> TurtleChoice::makeAction() const {
    switch (kind) {
    case Leg: return std::make_unique<LegBetAction>(color);
    case Tile: return std::make_unique<SpectatorAction>(space, face);
    case Race: return std::make_unique<RaceBetAction>(color, winner);
    default: return std::make_unique<RollAction>();
    }
}

namespace {
// 手上這些單段下注牌，在某組機率下期望能拿多少
double legBetsValue(const std::vector<std::pair<int, int>>& bets, const double first[], const double second[]) {
    double v = 0;
    for (auto& b : bets) v += b.second * first[b.first] + 1 * second[b.first] - (1 - first[b.first] - second[b.first]);
    return v;
}

// 放觀眾板的試算：把這一段剩下的骰子全部列出來，
// 累計「有幾次停在我的觀眾板上」和放了之後的單段名次機率
struct TileEval {
    double landings = 0;
    double first[TURTLES] = {}, second[TURTLES] = {};
};
void tileRec(const TurtleBoard& b, bool used[TURTLES], int left, double w, int me, TileEval& e) {
    if (left == 0 || b.anyFinished()) {
        int rank[TURTLES];
        b.ranking(rank);
        e.first[rank[0]] += w;
        e.second[rank[1]] += w;
        return;
    }
    double share = w / (left * 3);
    for (int c = 0; c < TURTLES; ++c) {
        if (used[c]) continue;
        used[c] = true;
        for (int d = 1; d <= 3; ++d) {
            TurtleBoard nb = b;
            auto r = nb.move(c, d);
            if (r.tileOwner == me) e.landings += share;
            tileRec(nb, used, left - 1, share, me, e);
        }
        used[c] = false;
    }
}
}  // namespace

TurtleChoice planTurtleAI(const TurtleGame& g, int difficulty, std::mt19937& rng) {
    const int me = g.current;
    const double noise[3] = {2.5, 0.6, 0.1};   // 越簡單，判斷越亂
    std::normal_distribution<double> jitter(0, noise[std::clamp(difficulty, 0, 2)]);
    TurtleGame::Odds o = g.odds(difficulty >= 2 ? 3000 : 800);

    std::vector<TurtleChoice> options;

    // 1. 擲骰：穩拿 1 元
    if (g.canRoll()) {
        TurtleChoice c;
        c.kind = TurtleChoice::Roll;
        c.ev = 1.0;
        c.reason = "擲骰穩拿 1 元";
        options.push_back(c);
    }

    // 2. 單段下注：每個顏色最上面那張
    for (int t = 0; t < TURTLES; ++t) {
        if (!g.canTakeLeg(t)) continue;
        int v = g.legStack[t].back();
        TurtleChoice c;
        c.kind = TurtleChoice::Leg;
        c.color = t;
        c.ev = v * o.legFirst[t] + o.legSecond[t] - (1 - o.legFirst[t] - o.legSecond[t]);
        c.reason = std::string(turtleName(t)) + "這段第一的機率 " + std::to_string((int)std::lround(o.legFirst[t] * 100)) + "%";
        options.push_back(c);
    }

    // 3. 終局下注：越早押、猜中拿越多（前面已經有人押的話，名次往後）
    for (int t = 0; t < TURTLES; ++t) {
        if (!g.canRaceBet(me, t)) continue;
        for (int w = 0; w < 2; ++w) {
            bool winner = (w == 0);
            double p = winner ? o.raceWin[t] : o.raceLose[t];
            int before = (int)(winner ? g.winnerBets.size() : g.loserBets.size());
            int place = std::min(4, (int)std::lround(before * p));   // 預估前面有幾個人也猜對
            TurtleChoice c;
            c.kind = TurtleChoice::Race;
            c.color = t;
            c.winner = winner;
            c.ev = p * config::turtlePay[place] - (1 - p);
            c.reason = std::string(turtleName(t)) + (winner ? "最後奪冠" : "最後墊底") + "的機率 " +
                       std::to_string((int)std::lround(p * 100)) + "%";
            options.push_back(c);
        }
    }

    // 4. 荷葉／爛泥（觀眾板）：把每顆空石頭、正反兩面都試算一次（每個難度都會；簡單的雜訊大，常常放得不好）
    //    骰子還有 5 顆時要試算的情況太多（會卡一下），所以至少擲出一顆後才考慮
    if (g.diceLeft() > 0 && g.diceLeft() < TURTLES) {
        double now = legBetsValue(g.legBets[me], o.legFirst, o.legSecond);
        for (int s = 1; s < TRACK; ++s) {
            if (!g.canPlaceTile(me, s)) continue;
            for (int face : {1, -1}) {
                TurtleBoard b = g.board;
                b.tile[s] = (signed char)face;
                b.tileOwner[s] = (signed char)me;
                bool used[TURTLES];
                for (int c = 0; c < TURTLES; ++c) used[c] = g.rolled[c];
                TileEval e;
                tileRec(b, used, g.diceLeft(), 1.0, me, e);
                TurtleChoice c;
                c.kind = TurtleChoice::Tile;
                c.space = s;
                c.face = face;
                c.ev = e.landings + legBetsValue(g.legBets[me], e.first, e.second) - now;
                c.reason = std::string(face > 0 ? "荷葉" : "爛泥") + "：預估有 " + std::to_string((int)std::lround(e.landings * 100)) + "% 的機會被踩到";
                options.push_back(c);
            }
        }
    }

    if (options.empty()) return TurtleChoice{};   // 不會發生：骰子擲完就換段了
    TurtleChoice best;
    double bestScore = -1e9;
    for (auto& c : options) {
        double s = c.ev + jitter(rng);
        if (s > bestScore) { bestScore = s; best = c; }
    }
    return best;
}
