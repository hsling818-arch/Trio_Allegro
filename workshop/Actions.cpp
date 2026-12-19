#include "Actions.h"
#include <map>

// 一般行動共同的條件：玩家回合、還有行動次數
static bool normalTurn(const WorkshopGame& g) { return g.stage == Stage::PlayerTurn && g.actionsLeft > 0; }

// ---- 拿拼圖 ----
bool TakePuzzleAction::canExecute(const WorkshopGame& g) const {
    return normalTurn(g) && slot >= 0 && slot < 9 && g.grid[slot].valid() && (int)g.hand.size() < WorkshopGame::HAND_MAX;
}
void TakePuzzleAction::execute(WorkshopGame& g) { g.takePuzzle(slot); }

// ---- 拿 1 級拼塊 ----
bool TakeBasicPieceAction::canExecute(const WorkshopGame& g) const { return normalTurn(g) && g.reserve[P1] > 0; }
void TakeBasicPieceAction::execute(WorkshopGame& g) {
    g.reserve[P1]--;
    g.supply[P1]++;
}

// ---- 升級 ----
bool UpgradeAction::canExecute(const WorkshopGame& g) const {
    return normalTurn(g) && from >= 0 && from < PIECE_COUNT && to >= 0 && to < PIECE_COUNT && g.supply[from] > 0 &&
           g.reserve[to] > 0 && legal(from, to);
}
void UpgradeAction::execute(WorkshopGame& g) {
    g.supply[from]--;
    g.reserve[from]++;
    g.reserve[to]--;
    g.supply[to]++;
}

// ---- 放拼塊 ----
static bool placeOk(const WorkshopGame& g, const PlaceAction& p) {
    return p.handIndex >= 0 && p.handIndex < (int)g.hand.size() && p.type >= 0 && p.type < PIECE_COUNT &&
           g.supply[p.type] > 0 && p.shape.size() == (int)pieceInfo(p.type).cells.size() &&
           g.hand[p.handIndex].canPlace(p.shape, p.ox, p.oy);
}
bool PlaceAction::canExecute(const WorkshopGame& g) const { return normalTurn(g) && placeOk(g, *this); }
void PlaceAction::placeOnly(WorkshopGame& g) {
    g.supply[type]--;
    g.hand[handIndex].place(shape, type, ox, oy);
}
void PlaceAction::execute(WorkshopGame& g) {
    placeOnly(g);
    g.checkCompletions(true);
}

// ---- 最後修飾（繼承 PlaceAction，只改規則細節）----
bool FinishingPlaceAction::canExecute(const WorkshopGame& g) const {
    return g.stage == Stage::Finishing && placeOk(g, *this);
}
void FinishingPlaceAction::execute(WorkshopGame& g) {
    placeOnly(g);
    g.finishingPenalty++;
    g.checkCompletions(false);   // 完成也拿不到獎勵拼塊
}

// ---- 大師行動 ----
bool MasterAction::canExecute(const WorkshopGame& g) const {
    if (!normalTurn(g) || g.masterUsed || parts.empty()) return false;
    std::map<int, int> need;
    std::vector<bool> used(g.hand.size(), false);
    for (auto& p : parts) {
        if (p.handIndex < 0 || p.handIndex >= (int)g.hand.size() || used[p.handIndex]) return false;   // 每張拼圖最多一片
        used[p.handIndex] = true;
        if (!g.hand[p.handIndex].canPlace(p.shape, p.ox, p.oy)) return false;
        if (p.type < 0 || p.type >= PIECE_COUNT) return false;
        if (++need[p.type] > g.supply[p.type]) return false;
    }
    return true;
}
void MasterAction::execute(WorkshopGame& g) {
    for (auto& p : parts) {
        g.supply[p.type]--;
        g.hand[p.handIndex].place(p.shape, p.type, p.ox, p.oy);
    }
    g.masterUsed = true;
    g.checkCompletions(true);   // 全部放完才一起結算完成的拼圖
}
