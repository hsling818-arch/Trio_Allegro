#include "TurtleGame.h"
#include <algorithm>
#include <cstring>
#include "../core/Config.h"

// ----- 跑道 -----
TurtleBoard::TurtleBoard() {
    std::memset(cell, -1, sizeof(cell));
    std::memset(count, 0, sizeof(count));
    std::memset(tile, 0, sizeof(tile));
    std::memset(tileOwner, -1, sizeof(tileOwner));
}

void TurtleBoard::put(int c, int space) { cell[space][count[space]++] = (signed char)c; }

void TurtleBoard::where(int c, int& space, int& height) const {
    for (int s = 0; s < CELLS; ++s)
        for (int i = 0; i < count[s]; ++i)
            if (cell[s][i] == c) { space = s; height = i; return; }
    space = height = -1;
}

// 移動烏龜 c：它和背上的烏龜一起走 steps 格，疊到目的地那一疊的最上面
TurtleBoard::MoveResult TurtleBoard::move(int c, int steps) {
    MoveResult r;
    int s, h;
    where(c, s, h);
    r.from = s;
    for (int i = h; i < count[s]; ++i) r.group.push_back(cell[s][i]);   // 背上的一起走
    count[s] = (signed char)h;

    int dest = std::min(s + steps, CELLS - 1);
    r.landed = dest;
    if (dest < TRACK && tile[dest] != 0) {   // 踩到觀眾板
        r.tileOwner = tileOwner[dest];
        if (tile[dest] > 0) dest = std::min(dest + 1, CELLS - 1);
        else { dest = dest - 1; r.under = true; }
    }
    r.to = dest;
    r.finished = dest >= TRACK;

    if (r.under) {   // 鑽到那一疊的最下面：原本的烏龜往上挪
        int n = (int)r.group.size();
        for (int i = count[dest] - 1; i >= 0; --i) cell[dest][i + n] = cell[dest][i];
        for (int i = 0; i < n; ++i) cell[dest][i] = (signed char)r.group[i];
    } else {
        for (int i = 0; i < (int)r.group.size(); ++i) cell[dest][count[dest] + i] = (signed char)r.group[i];
    }
    count[dest] = (signed char)(count[dest] + r.group.size());
    return r;
}

// 名次：跑最遠的在前；同一格裡，疊在最上面的在前
void TurtleBoard::ranking(int out[TURTLES]) const {
    int k = 0;
    for (int s = CELLS - 1; s >= 0; --s)
        for (int i = count[s] - 1; i >= 0; --i) out[k++] = cell[s][i];
}

bool TurtleBoard::anyFinished() const {
    for (int s = TRACK; s < CELLS; ++s)
        if (count[s] > 0) return true;
    return false;
}

// ----- 一場比賽 -----
TurtleGame::TurtleGame(int players, unsigned seed) : players(std::clamp(players, 2, MAX_PLAYERS)), rng(seed) {
    coins.fill(0);
    for (int p = 0; p < this->players; ++p) coins[p] = config::turtleCoins;
    tilePos.fill(-1);
    for (int c = 0; c < TURTLES; ++c) legStack[c] = {2, 3, 5};
    // 開局：每隻烏龜依隨機順序擲一次，放在第 1～3 格（後放的疊在上面）
    std::vector<int> order = {0, 1, 2, 3, 4};
    std::shuffle(order.begin(), order.end(), rng);
    for (int c : order) board.put(c, std::uniform_int_distribution<int>(0, 2)(rng));
}

int TurtleGame::diceLeft() const {
    int n = 0;
    for (bool r : rolled) n += !r;
    return n;
}

bool TurtleGame::perform(TurtleAction& a) {
    if (over || !a.canExecute(*this)) return false;
    a.execute(*this);
    current = (current + 1) % players;
    return true;
}

bool TurtleGame::canPlaceTile(int player, int space) const {
    if (over || space < 1 || space >= TRACK) return false;   // 第一格不能放
    if (tilePos[player] >= 0) return false;                   // 已經放了：固定到這一段結束才收回，不能移動
    if (board.count[space] > 0) return false;                 // 有烏龜的格子不能放
    for (int d = -1; d <= 1; ++d) {                           // 不能放在別人觀眾板的上面或隔壁
        int s = space + d;
        if (s < 0 || s >= TRACK) continue;
        if (board.tile[s] != 0 && board.tileOwner[s] != player) return false;
    }
    return true;
}

std::vector<TurtleGame::Payout> TurtleGame::scoreLeg() {
    std::vector<Payout> out;
    int rank[TURTLES];
    board.ranking(rank);
    for (int p = 0; p < players; ++p) {
        int delta = 0;
        for (auto& b : legBets[p]) {
            if (b.first == rank[0]) delta += b.second;
            else if (b.first == rank[1]) delta += 1;
            else delta -= 1;
        }
        if (config::invincible && p == 0) delta = 3 * std::abs(delta);   // 無敵：玩家不會賠，還拿三倍
        if (!legBets[p].empty()) {
            int before = coins[p];
            coins[p] = std::max(0, coins[p] + delta);
            out.push_back({p, coins[p] - before, "單段下注"});
        }
        legBets[p].clear();
    }
    // 重設下一段：下注牌放回、觀眾板收回、骰子放回骰筒
    for (int c = 0; c < TURTLES; ++c) legStack[c] = {2, 3, 5};
    for (int s = 0; s < TRACK; ++s) { board.tile[s] = 0; board.tileOwner[s] = -1; }
    tilePos.fill(-1);
    tickets.fill(0);
    for (bool& r : rolled) r = false;
    if (!board.anyFinished()) leg++;
    return out;
}

std::vector<TurtleGame::Payout> TurtleGame::scoreRace() {
    std::vector<Payout> out;
    int rank[TURTLES];
    board.ranking(rank);
    auto pay = [&](const std::vector<RaceBet>& bets, int target, const char* why) {
        int k = 0;
        for (auto& b : bets) {
            int before = coins[b.player];
            if (config::invincible && b.player == 0) coins[0] += config::turtlePay[0];   // 無敵：怎麼押都對
            else if (b.color == target) coins[b.player] += config::turtlePay[std::min(k++, 4)];
            else coins[b.player] = std::max(0, coins[b.player] - 1);
            out.push_back({b.player, coins[b.player] - before, why});
        }
    };
    pay(winnerBets, rank[0], "押冠軍");
    pay(loserBets, rank[TURTLES - 1], "押墊底");
    over = true;
    return out;
}

int TurtleGame::winnerIndex() const {
    int best = 0;
    for (int p = 1; p < players; ++p)
        if (coins[p] > coins[best]) best = p;
    return best;
}

// 機率
// 單段：剩下的骰子「哪顆先出、各擲幾點」全部列出來（最多 5! × 3^5 ≈ 2.9 萬種），精確計算
// 終局：要跨好幾段，全部列出來太多，改成隨機模擬到比賽結束很多次
namespace {
void legRec(const TurtleBoard& b, bool used[TURTLES], int left, double w, TurtleGame::Odds& o) {
    if (left == 0 || b.anyFinished()) {
        int rank[TURTLES];
        b.ranking(rank);
        o.legFirst[rank[0]] += w;
        o.legSecond[rank[1]] += w;
        return;
    }
    double share = w / (left * 3);
    for (int c = 0; c < TURTLES; ++c) {
        if (used[c]) continue;
        used[c] = true;
        for (int d = 1; d <= 3; ++d) {
            TurtleBoard nb = b;
            nb.move(c, d);
            legRec(nb, used, left - 1, share, o);
        }
        used[c] = false;
    }
}
}  // namespace

void TurtleGame::legOdds(Odds& o) const {
    bool used[TURTLES];
    for (int c = 0; c < TURTLES; ++c) used[c] = rolled[c];
    legRec(board, used, diceLeft(), 1.0, o);
}

void TurtleGame::raceOdds(Odds& o, int samples) const {
    std::mt19937 r(12345u + leg * 31u + diceLeft());   // 固定種子：同一個局面算出來的機率一樣（畫面不會跳動）
    for (int n = 0; n < samples; ++n) {
        TurtleBoard b = board;
        bool used[TURTLES];
        for (int c = 0; c < TURTLES; ++c) used[c] = rolled[c];
        while (!b.anyFinished()) {
            int left[TURTLES], k = 0;
            for (int c = 0; c < TURTLES; ++c)
                if (!used[c]) left[k++] = c;
            if (k == 0) {   // 這一段結束：觀眾板收回、骰子放回
                for (int s = 0; s < TRACK; ++s) b.tile[s] = 0;
                for (bool& u : used) u = false;
                continue;
            }
            int c = left[std::uniform_int_distribution<int>(0, k - 1)(r)];
            used[c] = true;
            b.move(c, std::uniform_int_distribution<int>(1, 3)(r));
        }
        int rank[TURTLES];
        b.ranking(rank);
        o.raceWin[rank[0]] += 1.0 / samples;
        o.raceLose[rank[TURTLES - 1]] += 1.0 / samples;
    }
}

TurtleGame::Odds TurtleGame::odds(int raceSamples) const {
    Odds o;
    if (board.anyFinished()) {
        int rank[TURTLES];
        board.ranking(rank);
        o.legFirst[rank[0]] = o.raceWin[rank[0]] = 1;
        o.legSecond[rank[1]] = 1;
        o.raceLose[rank[TURTLES - 1]] = 1;
        return o;
    }
    legOdds(o);
    if (raceSamples > 0) raceOdds(o, raceSamples);
    return o;
}

// ----- 行動 -----
void LegBetAction::execute(TurtleGame& g) {
    int v = g.legStack[color].back();
    g.legStack[color].pop_back();
    g.legBets[g.current].push_back({color, v});
}

void RollAction::execute(TurtleGame& g) {
    int left[TURTLES], k = 0;
    for (int c = 0; c < TURTLES; ++c)
        if (!g.rolled[c]) left[k++] = c;
    int c = left[std::uniform_int_distribution<int>(0, k - 1)(g.rng)];   // 骰筒裡隨機掉出一顆
    int d = std::uniform_int_distribution<int>(1, 3)(g.rng);
    g.rolled[c] = true;
    g.lastColor = c;
    g.lastDie = d;
    g.lastMove = g.board.move(c, d);
    g.coins[g.current] += 1;   // 擲骰的人拿 1 元
    g.tickets[g.current]++;
    if (g.lastMove.tileOwner >= 0) g.coins[g.lastMove.tileOwner] += 1;   // 觀眾板的主人拿 1 元
}

void SpectatorAction::execute(TurtleGame& g) {
    int p = g.current;
    g.board.tile[space] = (signed char)face;
    g.board.tileOwner[space] = (signed char)p;
    g.tilePos[p] = space;
}

void RaceBetAction::execute(TurtleGame& g) {
    g.raceCardUsed[g.current][color] = true;
    (winner ? g.winnerBets : g.loserBets).push_back({g.current, color});
}
