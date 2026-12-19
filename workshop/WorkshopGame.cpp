#include "WorkshopGame.h"
#include <algorithm>
#include "../core/Config.h"
#include "Actions.h"

// 開局（官方單人規則）
// 牌堆：10 張灰色在下、15 張白色在上；翻 9 張成 3x3
// 欄位上方放 1 / 2 / 1 個 1 級拼塊當鎖；對手依難度拿 6 / 3 / 0 個
// 玩家起始：1 級、2 級拼塊各一個
WorkshopGame::WorkshopGame(int oppStartPieces, unsigned seed) : rng(seed) {
    for (int t = 0; t < PIECE_COUNT; ++t) reserve[t] = pieceInfo(t).reserveCount;

    for (int i = 0; i < 10; ++i) deck.push_back(PuzzleCard::generate(nextId++, true, rng));
    for (int i = 0; i < 15; ++i) deck.push_back(PuzzleCard::generate(nextId++, false, rng));
    for (int s = 0; s < 9; ++s) refill(s);

    reserve[P1] -= 4;                    // 鎖：1 + 2 + 1
    oppSupply = oppStartPieces;
    reserve[P1] -= oppStartPieces;
    supply[P1] = 1; reserve[P1]--;
    supply[P2] = 1; reserve[P2]--;
}

void WorkshopGame::refill(int slot) {
    if (deck.empty()) {
        grid[slot] = PuzzleCard();
    } else {
        grid[slot] = deck.back();
        deck.pop_back();
    }
    if (deck.empty()) endTriggered = true;
}

// ----- 玩家 -----
bool WorkshopGame::perform(Action& a) {
    lastCompletions.clear();
    if (!a.canExecute(*this)) return false;
    a.execute(*this);                       // 虛擬函式：實際執行哪一種由物件決定
    if (a.costsAction() && !config::invincible) actionsLeft--;   // 無敵：行動次數用不完
    return true;
}

bool WorkshopGame::takePuzzle(int slot) {
    if (slot < 0 || slot >= 9 || !grid[slot].valid() || (int)hand.size() >= HAND_MAX) return false;
    hand.push_back(grid[slot]);
    int col = slot % 3;
    if (locks[col] > 0) {   // 單人規則：從這欄拿拼圖，就把這欄上方一個拼塊交給對手
        locks[col]--;
        oppSupply++;
    }
    refill(slot);
    return true;
}

int WorkshopGame::takeFromReserve(int type) {
    if (reserve[type] > 0) { reserve[type]--; return type; }
    for (int lvl = pieceLevel(type); lvl >= 1; --lvl)   // 換同級，再換低一級
        for (int t = 0; t < PIECE_COUNT; ++t)
            if (pieceLevel(t) == lvl && reserve[t] > 0) { reserve[t]--; return t; }
    return -1;
}

void WorkshopGame::checkCompletions(bool giveRewards) {
    for (int i = (int)hand.size() - 1; i >= 0; --i) {
        if (!hand[i].complete()) continue;
        PuzzleCard done = hand[i];
        for (int t : done.placedTypes) supply[t]++;      // 拼塊全部拿回來
        int got = giveRewards ? takeFromReserve(done.reward) : -1;
        if (got >= 0) supply[got]++;
        myPile.push_back(done);
        lastCompletions.push_back({done, i, got});
        hand.erase(hand.begin() + i);
    }
}

// 每一輪：對手先、玩家後。玩家結束回合 = 這一輪結束
// 牌堆用完時，把這一輪打完，再玩最後一整輪（對手 → 玩家），所以玩家永遠是最後行動的人
void WorkshopGame::endPlayerTurn() {
    if (stage != Stage::PlayerTurn) return;
    if (finalTurn) {                      // 最後一輪的玩家回合結束 → 最後修飾
        stage = Stage::Finishing;
        return;
    }
    if (endTriggered) finalTurn = true;   // 牌堆已經用完：下一輪是最後一輪
    turn++;
    stage = Stage::OppTurn;
}

void WorkshopGame::finishFinishing() {
    if (stage == Stage::Finishing) stage = Stage::Over;
}

// 對手（AI）
// 只能拿沒有被鎖的欄位，挑分數最高的；同分時由左到右、由上到下
OppPlan WorkshopGame::oppPlan() const {
    OppPlan best;
    if (locks[0] > 0 && locks[1] > 0 && locks[2] > 0) {   // 三欄都被鎖：這回合什麼都不拿，只解鎖
        best.release = true;
        return best;
    }
    int bestPts = -1;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) {
            int s = row * 3 + col;
            if (locks[col] > 0 || !grid[s].valid()) continue;
            int v = gentle ? 100 - grid[s].points : grid[s].points;
            if (v > bestPts) { bestPts = v; best.slot = s; best.col = col; }
        }
    return best;
}

void WorkshopGame::oppTake(const OppPlan& p) {
    if (p.slot < 0) return;
    oppPile.push_back(grid[p.slot]);
    grid[p.slot] = PuzzleCard();
}

void WorkshopGame::oppMoveLocks(const OppPlan& p) {
    if (p.col < 0) return;
    locks[p.col] += oppSupply;   // 對手所有拼塊都鎖到這一欄
    oppSupply = 0;
    for (int c = 0; c < 3; ++c)  // 其它欄各移一個過來
        if (c != p.col && locks[c] > 0) { locks[c]--; locks[p.col]++; }
}

void WorkshopGame::oppRefill(const OppPlan& p) {
    if (p.slot >= 0) refill(p.slot);
}

void WorkshopGame::oppRelease() {
    for (int c = 0; c < 3; ++c)
        if (locks[c] > 0) { locks[c]--; reserve[P1]++; }   // 回公共庫存，不是給對手
}

void WorkshopGame::oppEndTurn() {   // 對手做完 → 同一輪的玩家回合
    actionsLeft = config::blockActions;
    masterUsed = false;
    stage = Stage::PlayerTurn;
}

// ----- 計分 -----
int WorkshopGame::myPileScore() const {
    int s = 0;
    for (auto& p : myPile) s += p.points;
    return s;
}
int WorkshopGame::unfinishedPenalty() const {
    int s = 0;
    for (auto& p : hand) s += p.points;
    return s;
}
int WorkshopGame::myScore() const { return myPileScore() - finishingPenalty - unfinishedPenalty(); }
int WorkshopGame::oppScore() const {
    int s = 0;
    for (auto& p : oppPile) s += p.points;
    return s;
}
