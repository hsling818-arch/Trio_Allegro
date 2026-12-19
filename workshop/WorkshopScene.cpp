#include "WorkshopScene.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <allegro5/allegro_primitives.h>
#include "../core/Config.h"
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"
#include "../core/SoundCenter.h"
#include "BlockRuleBook.h"
#include "PieceArt.h"
#include "PuzzleArt.h"

using namespace gfx;
using namespace tableart;

namespace {
const ALLEGRO_COLOR BLACK = rgb(0, 0, 0);

Rect lerpRect(const Rect& a, const Rect& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t, a.h + (b.h - a.h) * t};
}
void blackRound(const Rect& r, float rad, float dx, float dy) {
    al_draw_filled_rounded_rectangle(r.x + dx, r.y + dy, r.x + r.w + dx, r.y + r.h + dy, rad, rad, BLACK);
}
}  // namespace

// ----- 建構 -----
WorkshopScene::WorkshopScene()
    : TabletopScene(std::make_unique<BlockRuleBook>(),
                    {"BLOCK  PROJECT", "方塊計畫", "單人拼圖策略 · 在牌堆用完前，分數贏過對手"},
                    {{"難度",
                      {"入門", "標準", "挑戰", "地獄"},
                      {"練習用：對手改拿分數最低的拼圖", "官方規則：對手起始有 6 個鎖", "官方規則：對手起始有 3 個鎖", "官方規則：對手沒有鎖"},
                      &difficulty}}) {
    for (float& a : slotAppear) a = 1;
    btnEnd = addPlayButton({1000, 584, 248, 46}, "結束回合", [this] { doEnd(); });
}

// ----- 流程 -----
// 開一局（父類別 startGame() 已經切到遊戲中、清掉步驟與粒子）
void WorkshopScene::newGame() {
    auto& dc = DataCenter::get();
    unsigned seed = dc.argSeed ? (unsigned)dc.argSeed : std::random_device{}();
    game = std::make_unique<WorkshopGame>(config::blockLocks[difficulty], seed);
    game->gentle = (difficulty == 0);
    cancelAll();
    flyers.clear();
    pieceFlyers.clear();
    highlightSlot = -1;
    for (int s = 0; s < 9; ++s) slotAppear[s] = -0.08f * s;   // 一張一張發到桌上
    SoundCenter::get().play(SoundFX::Deal);
    queue(1.3f, {});                                            // 發完牌 → 每一輪都由對手先開始
    queue(0, [this] { startOppTurn(); });
}

bool WorkshopScene::playerCanAct() const {
    return phase == Phase::Play && game && !busy() && game->stage == Stage::PlayerTurn && game->actionsLeft > 0;
}

// 自動展示：先拿拼圖（最多同時拼兩張），再放拼塊，放不下就拿一個新的單格
void WorkshopScene::autoMove() {
    if (game->stage == Stage::Finishing) {
        doEnd();
        return;
    }
    // 1. 拿分數最高的拼圖（快結束時就不再拿，免得沒拼完扣分）
    int best = -1;
    for (int s = 0; s < 9; ++s)
        if (game->grid[s].valid() && (best < 0 || game->grid[s].points > game->grid[best].points)) best = s;
    if (best >= 0 && game->hand.size() < 2 && !game->endTriggered) {
        takePuzzle(best);
        return;
    }
    // 2. 放拼塊：從大的開始，每種轉法、每個位置都試試看
    for (int type = PIECE_COUNT - 1; type >= 0; --type) {
        if (game->supply[type] <= 0) continue;
        for (const Shape& shape : allOrientations(type))
            for (int i = 0; i < (int)game->hand.size(); ++i)
                for (int y = 0; y < PuzzleCard::N; ++y)
                    for (int x = 0; x < PuzzleCard::N; ++x)
                        if (game->hand[i].canPlace(shape, x, y)) {
                            heldType = type;
                            heldShape = shape;
                            placeHeld(i, x, y);
                            return;
                        }
    }
    // 3. 沒有拼塊可以放：拿一個單格；連單格都沒有就結束回合
    if (!game->hand.empty() && game->reserve[P1] > 0) doTakeBasic();
    else doEnd();
}

bool WorkshopScene::canHandlePieces() const {
    return playerCanAct() || (phase == Phase::Play && game && !busy() && game->stage == Stage::Finishing);
}

void WorkshopScene::cancelAll() {
    holding = false;
    heldType = -1;
    masterMode = false;
    tentative.clear();
    dragging = false;
}

void WorkshopScene::afterAction() {
    auto& fc = FontCenter::get();
    Rect pile = myPileRect();
    for (auto& c : game->lastCompletions) {
        Rect from = handRect(c.handIndex);
        Flyer f{c.card, from, pile, 0, 0.85f};
        f.toPile = 1;
        flyers.push_back(f);
        spawnSparks(fx, from.cx(), from.cy(), 12, brass());
        if (c.card.points > 0)
            fx.push_back(std::make_unique<FloatingText>(pile.cx(), pile.y - 24, "+" + std::to_string(c.card.points), brass(),
                                                        fc[FontRole::Serif], 1.6f));
        for (int t : c.card.placedTypes) typeGlow[t] = 1;
        if (c.rewardType >= 0) typeGlow[c.rewardType] = 1.4f;
    }
    if (!game->lastCompletions.empty()) SoundCenter::get().play(SoundFX::Trio);

    if (game->stage == Stage::PlayerTurn && game->actionsLeft == 0) {
        cancelAll();
        queue(0.9f, {});
        queue(0, [this] { endRound(); });
    }
}

// 玩家結束回合 = 這一輪結束：進入下一輪（對手先），或最後一輪結束 → 最後修飾
void WorkshopScene::endRound() {
    cancelAll();
    game->endPlayerTurn();
    if (game->stage == Stage::Finishing) {
        if (game->hand.empty()) game->finishFinishing();   // 沒有未完成的拼圖 → 直接算分
        else showBanner("最後修飾", 1.5f);
        SoundCenter::get().play(SoundFX::Turn);
    } else {
        startOppTurn();
    }
}

// 對手回合：拆成幾步慢慢演
void WorkshopScene::startOppTurn() {
    cancelAll();
    showBanner(game->finalTurn ? "最後一輪 · 對手回合" : "對手回合", 1.1f);
    SoundCenter::get().play(SoundFX::Turn);
    queue(1.0f, {});
    queue(0.9f, [this] {   // 1. 看中一張拼圖
        plan = game->oppPlan();
        highlightSlot = plan.slot;
        if (plan.slot >= 0) SoundCenter::get().play(SoundFX::Aim);
    });
    queue(0.8f, [this] {   // 2. 拿走
        highlightSlot = -1;
        if (plan.slot < 0) return;
        Flyer f{game->grid[plan.slot], marketRect(plan.slot), oppPileRect(), 0, 0.75f};
        f.toPile = 2;
        flyers.push_back(f);
        game->oppTake(plan);
        oppPulse = 1;
        SoundCenter::get().play(SoundFX::Flip);
    });
    queue(0.9f, [this] {   // 3. 把鎖搬到那一欄（每個鎖飛過去）
        if (plan.col < 0) return;
        int n = game->oppSupply, k = 0;
        for (int i = 0; i < n; ++i, ++k) {
            float x0, y0, x1, y1;
            oppLockPos(i, x0, y0);
            lockPos(plan.col, game->locks[plan.col] + k, x1, y1);
            pieceFlyers.push_back({P1, x0, y0, x1, y1, 15, 0, 0.5f, k * 0.05f, true});
        }
        for (int c = 0; c < 3; ++c)
            if (c != plan.col && game->locks[c] > 0) {
                float x0, y0, x1, y1;
                lockPos(c, game->locks[c] - 1, x0, y0);
                lockPos(plan.col, game->locks[plan.col] + k, x1, y1);
                pieceFlyers.push_back({P1, x0, y0, x1, y1, 15, 0, 0.5f, k * 0.05f, true});
                ++k;
            }
        game->oppMoveLocks(plan);
        lockPulse[plan.col] = 1;
        if (k > 0) SoundCenter::get().play(SoundFX::Snap, 0.8f);
    });
    queue(0.6f, [this] {   // 4. 補牌
        if (plan.slot < 0) return;
        game->oppRefill(plan);
        if (game->grid[plan.slot].valid()) {
            slotAppear[plan.slot] = 0;
            SoundCenter::get().play(SoundFX::Deal, 0.7f);
        }
    });
    queue(0.5f, [this] {   // 5. 上一回合結束時三欄都被鎖 → 這回合不拿拼圖，只把每欄拿掉一個鎖
        if (!plan.release) return;
        game->oppRelease();
        for (float& p : lockPulse) p = 1;
        showBanner("三欄都被鎖：對手這回合只解鎖", 1.4f);
        SoundCenter::get().play(SoundFX::Snap);
    });
    queue(0.1f, [this] {   // 6. 換玩家（同一輪）
        game->oppEndTurn();
        if (game->finalTurn) {
            showBanner("最後一回合", 1.5f);
        } else {
            showBanner("你的回合", 1.0f);
        }
        SoundCenter::get().play(SoundFX::Turn);
    });
    queue(0.7f, {});
}

// ----- 操作 -----
void WorkshopScene::pickType(int t) {
    if (!game || t < 0 || t >= PIECE_COUNT || !canHandlePieces()) return;
    if (viewSupply(t) <= 0) return;
    holding = true;
    heldType = t;
    heldShape = baseShape(t);
    SoundCenter::get().play(SoundFX::Click, 0.7f);
}

void WorkshopScene::tryPlace() {
    int hi, ox, oy;
    bool ok;
    if (!snapTarget(hi, ox, oy, ok)) return;
    if (!ok) {
        shake = 1;
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    placeHeld(hi, ox, oy);
}

// 把手上拿著的拼塊放到第 hi 張拼圖的 (ox, oy)
void WorkshopScene::placeHeld(int hi, int ox, int oy) {
    auto vh = viewHand();
    Rect hr = handRect(hi);
    float px, py, cell = cardCell(hr);
    puzzleOrigin(vh[hi], hr, px, py);

    bool done = false;
    if (game->stage == Stage::Finishing) {
        FinishingPlaceAction a(hi, heldType, heldShape, ox, oy);
        done = game->perform(a);
        if (done)
            fx.push_back(std::make_unique<FloatingText>(px + (ox + 0.5f) * cell, py + oy * cell, "-1", warn(),
                                                        FontCenter::get()[FontRole::SerifSmall]));
    } else if (masterMode) {
        tentative.push_back(PlaceAction(hi, heldType, heldShape, ox, oy));
        done = true;
    } else {
        PlaceAction a(hi, heldType, heldShape, ox, oy);
        done = game->perform(a);
    }
    if (!done) {
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    for (auto& c : heldShape.cells)
        spawnSparks(fx, px + (ox + c.x + 0.5f) * cell, py + (oy + c.y + 0.5f) * cell, 2, rgb(240, 228, 200));
    SoundCenter::get().play(SoundFX::Snap);
    holding = false;
    heldType = -1;
    if (!masterMode) afterAction();
}

void WorkshopScene::doTakeBasic() {
    if (!playerCanAct() || masterMode) return;
    TakeBasicPieceAction a;
    if (game->perform(a)) {
        Rect from = aidItemRect(P1);
        float x, y;
        if (supplyPosOf(P1, x, y)) pieceFlyers.push_back({P1, from.x, from.y, x, y, 30, 0, 0.45f, 0});
        typeGlow[P1] = 1;
        SoundCenter::get().play(SoundFX::Deal);
        afterAction();
    }
}

void WorkshopScene::doUpgrade(int to) {
    if (!holding || masterMode || !playerCanAct()) return;
    int from = heldType;
    UpgradeAction a(from, to);
    holding = false;
    heldType = -1;
    if (game->perform(a)) {
        Rect r = aidItemRect(to);
        float x, y;
        if (supplyPosOf(to, x, y)) pieceFlyers.push_back({to, r.x, r.y, x, y, 30, 0, 0.5f, 0});
        typeGlow[to] = 1;
        SoundCenter::get().play(SoundFX::Match);
        afterAction();
    } else {
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
    }
}

void WorkshopScene::doMaster() {
    if (!game || busy() || game->stage != Stage::PlayerTurn) return;
    if (!masterMode) {
        if (game->actionsLeft <= 0 || game->masterUsed || game->hand.empty()) {
            SoundCenter::get().play(SoundFX::Fail, 0.4f);
            return;
        }
        holding = false;
        masterMode = true;
        tentative.clear();
        SoundCenter::get().play(SoundFX::Click);
        return;
    }
    if (tentative.empty()) {   // 什麼都沒放 → 取消
        cancelAll();
        return;
    }
    MasterAction m;
    for (auto& p : tentative) m.add(p);
    cancelAll();
    if (game->perform(m)) {   // 多型：MasterAction 也是一個 Action
        SoundCenter::get().play(SoundFX::Match);
        afterAction();
    } else {
        SoundCenter::get().play(SoundFX::Fail);
    }
}

void WorkshopScene::doEnd() {
    if (!game || busy()) return;
    if (game->stage == Stage::PlayerTurn) {
        endRound();
    } else if (game->stage == Stage::Finishing) {
        cancelAll();
        game->finishFinishing();
    }
}

void WorkshopScene::takePuzzle(int s) {
    if (!playerCanAct() || masterMode || holding) return;
    if ((int)game->hand.size() >= WorkshopGame::HAND_MAX) {
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    int col = s % 3, lockBefore = game->locks[col];
    float lx = 0, ly = 0;
    if (lockBefore > 0) lockPos(col, lockBefore - 1, lx, ly);
    PuzzleCard card = game->grid[s];
    TakePuzzleAction a(s);
    if (!game->perform(a)) return;
    int hi = (int)game->hand.size() - 1;
    Flyer f{card, marketRect(s), handRect(hi), 0, 0.55f};
    f.hideHand = hi;
    flyers.push_back(f);
    if (game->grid[s].valid()) slotAppear[s] = -0.3f;
    SoundCenter::get().play(SoundFX::Flip);
    if (lockBefore > 0) {   // 鎖交給對手：看得到它飛過去
        float x1, y1;
        oppLockPos(game->oppSupply - 1, x1, y1);
        pieceFlyers.push_back({P1, lx, ly, x1, y1, 15, 0, 0.55f, 0.1f, true});
        oppPulse = 1;
    }
    afterAction();
}

// ----- 版面 -----
void WorkshopScene::puzzleOrigin(const PuzzleCard& c, const Rect& r, float& px, float& py) const { puzzleart::origin(c, r, px, py); }
void WorkshopScene::drawCard(const PuzzleCard& c, const Rect& r, const PuzzleCard* base, float alpha) { puzzleart::card(c, r, base, alpha); }

void WorkshopScene::lockPos(int col, int i, float& x, float& y) const {
    const int perRow = 6;
    const float s = 15, gap = 20;
    int row = i / perRow, k = i % perRow;
    float cx = marketRect(col).cx();
    x = cx - perRow * gap / 2 + k * gap + row * 6 + (gap - s) / 2;
    y = 136 - row * 9;
}

void WorkshopScene::oppLockPos(int i, float& x, float& y) const {
    i = std::max(0, i);
    x = 38 + (i % 10) * 22.f;
    y = 76 + (i / 10) * 21.f;
}

bool WorkshopScene::marketDrawRect(int s, Rect& out, float& alpha) const {
    if (!game->grid[s].valid()) return false;
    float a = clampf(slotAppear[s], 0, 1);
    if (a <= 0) return false;
    Rect r = marketRect(s);
    float e = easeOut(a);
    out = {r.x - (1 - e) * 60, r.y - (1 - e) * 40, r.w, r.h};   // 從牌堆方向滑進來
    alpha = std::min(1.f, a * 2);
    return true;
}

Rect WorkshopScene::aidItemRect(int type) const {
    Rect b = aidRect();
    const float cell = 12, gap = 20;
    int lvl = pieceLevel(type);
    float x = b.x + 64, rowCy = b.y + 66 + (lvl - 1) * 42.f;
    for (int t = 0; t < PIECE_COUNT; ++t) {
        if (pieceLevel(t) != lvl) continue;
        Shape s = baseShape(t);
        if (t == type) return {x, rowCy - s.height() * cell / 2, s.width() * cell, s.height() * cell};
        x += s.width() * cell + gap;
    }
    return {0, 0, 0, 0};
}

int WorkshopScene::handAt(float x, float y) const {
    if (!game) return -1;
    for (int i = 0; i < (int)game->hand.size(); ++i)
        if (handRect(i).contains(x, y)) return i;
    return -1;
}

int WorkshopScene::marketAt(float x, float y) const {
    for (int s = 0; s < 9; ++s)
        if (marketRect(s).contains(x, y) && game->grid[s].valid()) return s;
    return -1;
}

int WorkshopScene::aidAt(float x, float y) const {
    for (int t = 0; t < PIECE_COUNT; ++t) {
        Rect r = aidItemRect(t);
        if (Rect{r.x - 8, r.y - 8, r.w + 16, r.h + 16}.contains(x, y)) return t;
    }
    return -1;
}

bool WorkshopScene::coinAt(float x, float y) const { return std::hypot(x - coinX(), y - coinY()) < 30; }

int WorkshopScene::supplyAt(float x, float y) const {
    auto items = supplyLayout();
    for (int i = (int)items.size() - 1; i >= 0; --i)
        if (items[i].hit.contains(x, y)) return items[i].type;
    return -1;
}

std::vector<PuzzleCard> WorkshopScene::viewHand() const {
    std::vector<PuzzleCard> v = game->hand;
    for (auto& p : tentative)
        if (p.handIndex < (int)v.size()) v[p.handIndex].place(p.shape, p.type, p.ox, p.oy);
    return v;
}

int WorkshopScene::viewSupply(int t) const {
    int n = game->supply[t];
    for (auto& p : tentative)
        if (p.type == t) n--;
    return n;
}

// 我擁有的拼塊散放在桌上：有幾個就擺幾個，沒有的就不出現
std::vector<WorkshopScene::SupplyItem> WorkshopScene::supplyLayout() const {
    std::vector<SupplyItem> items;
    if (!game) return items;
    const float X0 = 458, X1 = 1244, Y0 = 298, Y1 = 452;
    for (float cell : {30.f, 26.f, 22.f, 18.f, 15.f}) {
        items.clear();
        float x = X0, y = Y0, rowH = 0;
        int idx = 0;
        for (int t = 0; t < PIECE_COUNT; ++t) {
            int n = viewSupply(t) - ((holding && heldType == t) ? 1 : 0);
            Shape s = baseShape(t);
            float w = s.width() * cell, h = s.height() * cell;
            for (int k = 0; k < n; ++k, ++idx) {
                if (x + w > X1) {
                    x = X0;
                    y += rowH + 18;
                    rowH = 0;
                }
                float jy = (float)((idx * 53) % 9 - 4) * 0.6f;   // 不要排得太整齊，像隨手放在桌上
                float jx = (float)((idx * 31) % 7 - 3) * 0.5f;
                items.push_back({t, x + jx, y + jy, cell, {x + jx - 4, y + jy - cell * 0.25f - 4, w + 8, h + 8}});
                x += w + cell * 0.8f;
                rowH = std::max(rowH, h);
            }
        }
        if (y + rowH <= Y1) break;
    }
    return items;
}

bool WorkshopScene::supplyPosOf(int type, float& x, float& y) const {
    auto items = supplyLayout();
    for (int i = (int)items.size() - 1; i >= 0; --i)
        if (items[i].type == type) {
            x = items[i].x;
            y = items[i].y;
            return true;
        }
    return false;
}

int WorkshopScene::flyingTo(int pile) const {
    int n = 0;
    for (auto& f : flyers) n += (f.toPile == pile);
    return n;
}

bool WorkshopScene::upgradeTarget(int t) const {
    return holding && !masterMode && playerCanAct() && t >= 0 && UpgradeAction::legal(heldType, t) && game->reserve[t] > 0;
}

bool WorkshopScene::snapTarget(int& hi, int& ox, int& oy, bool& ok) const {
    if (!holding || heldType < 0) return false;
    auto& dc = DataCenter::get();
    hi = handAt(dc.mouseX, dc.mouseY);
    if (hi < 0) return false;
    auto vh = viewHand();
    Rect hr = handRect(hi);
    float px, py, cell = cardCell(hr);
    puzzleOrigin(vh[hi], hr, px, py);
    ox = (int)std::lround((dc.mouseX - heldShape.width() * cell / 2 - px) / cell);
    oy = (int)std::lround((dc.mouseY - heldShape.height() * cell / 2 - py) / cell);
    ok = vh[hi].canPlace(heldShape, ox, oy) && viewSupply(heldType) > 0;
    if (masterMode)
        for (auto& p : tentative)
            if (p.handIndex == hi) ok = false;   // 大師行動：每張拼圖只能放一片
    return true;
}

// ----- update -----
bool WorkshopScene::gameOver() const { return game && game->stage == Stage::Over; }

// 每幀更新桌上的動畫（滑鼠已經換成桌面座標）
void WorkshopScene::updateTable(float fdt) {
    for (auto& f : flyers) f.t += fdt;
    flyers.erase(std::remove_if(flyers.begin(), flyers.end(), [](const Flyer& f) { return f.t >= f.dur; }), flyers.end());
    for (auto& f : pieceFlyers) f.t += fdt;
    pieceFlyers.erase(std::remove_if(pieceFlyers.begin(), pieceFlyers.end(), [](const PieceFlyer& f) { return f.t >= f.delay + f.dur; }),
                      pieceFlyers.end());
    for (float& a : slotAppear) a = std::min(1.f, a + fdt * 2.4f);
    for (float& p : lockPulse) p = std::max(0.f, p - fdt * 1.5f);
    for (float& g : typeGlow) g = std::max(0.f, g - fdt * 0.8f);
    oppPulse = std::max(0.f, oppPulse - fdt * 1.2f);
    shake = std::max(0.f, shake - fdt * 4);
    if (!game) return;
    btnEnd->enabled = !busy() && (game->stage == Stage::PlayerTurn || game->stage == Stage::Finishing);
    btnEnd->label = game->stage == Stage::Finishing ? "結算" : "結束回合";
}

// ----- 輸入 -----
// 父類別已經處理了規則書、按鈕，並把 (x, y) 換成桌面座標
void WorkshopScene::onPlayMouseDown(float x, float y, int button) {
    if (button == 2) {   // 右鍵：旋轉；大師行動中沒拿東西 → 取消
        if (holding) heldShape = heldShape.rotated();
        else if (masterMode) cancelAll();
        return;
    }
    if (button != 1 || busy()) return;

    if (coinAt(x, y)) { doMaster(); return; }

    if (holding) {
        if (handAt(x, y) >= 0) { tryPlace(); return; }
        int a = aidAt(x, y);
        if (a >= 0 && upgradeTarget(a)) { doUpgrade(a); return; }
        int t = supplyAt(x, y);
        if (t >= 0 && t != heldType) { pickType(t); dragging = true; downX = x; downY = y; return; }
        holding = false;   // 放回桌上
        heldType = -1;
        return;
    }
    int t = supplyAt(x, y);
    if (t >= 0) {
        pickType(t);
        dragging = holding;
        downX = x;
        downY = y;
        return;
    }
    if (aidAt(x, y) == P1) { doTakeBasic(); return; }
    int s = marketAt(x, y);
    if (s >= 0) takePuzzle(s);
}

void WorkshopScene::onPlayMouseUp(float x, float y, int button) {
    if (button != 1) return;
    if (holding && dragging && std::hypot(x - downX, y - downY) > 14) {   // 拖曳放下
        int hi, ox, oy;
        bool ok;
        int a = aidAt(x, y);
        if (snapTarget(hi, ox, oy, ok) && ok) tryPlace();
        else if (a >= 0 && upgradeTarget(a)) doUpgrade(a);
    }
    dragging = false;
}

void WorkshopScene::onPlayKey(int k) {
    if (k == ALLEGRO_KEY_ESCAPE) {
        if (holding) { holding = false; heldType = -1; }
        else if (masterMode) cancelAll();
        return;
    }
    if (busy()) return;
    if (k >= ALLEGRO_KEY_1 && k <= ALLEGRO_KEY_9) { pickType(k - ALLEGRO_KEY_1); return; }
    if (holding && k == ALLEGRO_KEY_R) { heldShape = heldShape.rotated(); return; }
    if (holding && k == ALLEGRO_KEY_F) { heldShape = heldShape.flipped(); return; }
    if (k == ALLEGRO_KEY_T) doTakeBasic();
    else if (k == ALLEGRO_KEY_A) doMaster();
    else if (k == ALLEGRO_KEY_E) doEnd();
    else if (k == ALLEGRO_KEY_ENTER) {
        if (masterMode) doMaster();
        else if (game->stage == Stage::Finishing) doEnd();
    }
}

// ----- 繪圖：桌上的各區域 -----
void WorkshopScene::drawShadows() {
    // 所有放在桌上的東西：一次畫進陰影圖層（自然模糊）
    shadow.begin();
    for (int s = 0; s < 9; ++s) {
        Rect r;
        float a;
        if (marketDrawRect(s, r, a)) blackRound(r, 5, 4, 10);
    }
    if (!game->deck.empty()) blackRound(deckRect(), 5, 4, 12);
    if (!game->oppPile.empty()) blackRound(oppPileRect(), 4, 3, 8);
    for (int i = 0; i < (int)game->hand.size(); ++i) blackRound(handRect(i), 8, 5, 15);
    if (!game->myPile.empty()) blackRound(myPileRect(), 5, 4, 10);
    blackRound(aidRect(), 6, 5, 14);
    for (auto& it : supplyLayout()) pieceart::mask(baseShape(it.type).cells, it.x + 3, it.y + 5, it.cell);
    static const std::vector<Cell> one = {{0, 0}};
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < game->locks[c]; ++i) {
            float x, y;
            lockPos(c, i, x, y);
            pieceart::mask(one, x + 2, y + 4, 15);
        }
    for (int i = 0; i < game->oppSupply; ++i) {
        float x, y;
        oppLockPos(i, x, y);
        pieceart::mask(one, x + 2, y + 4, 15);
    }
    shadow.end(0.5f);
}

void WorkshopScene::drawOpponent() {
    auto& fc = FontCenter::get();
    spaced(fc[FontRole::Tiny], textSub(), 36, 34, 0, "對手", 5);
    if (oppPulse > 0) {
        additive();
        al_draw_filled_rounded_rectangle(24, 24, 414, 124, 10, 10, rgba(190, 160, 108, 0.06f * oppPulse));
        normal();
    }
    for (int i = 0; i < game->oppSupply; ++i) {
        float x, y;
        oppLockPos(i, x, y);
        pieceart::lock(x, y, 15);
    }
    Rect pr = oppPileRect();
    int n = (int)game->oppPile.size() - flyingTo(2);
    if (n <= 0) {
        hairline(pr, line(0.08f), 4);
    } else {
        puzzleart::pile(puzzleart::Board::Light, pr, std::min(n, 4));
        drawCard(game->oppPile[n - 1], pr);
    }
    drawScore(400, 36, game->oppScore(), "分數", ALLEGRO_ALIGN_RIGHT);
}

void WorkshopScene::drawLocks() {
    for (int c = 0; c < 3; ++c) {
        if (lockPulse[c] > 0) {
            Rect m = marketRect(c);
            additive();
            al_draw_filled_rounded_rectangle(m.x, 118, m.x + m.w, 158, 8, 8, rgba(190, 160, 108, 0.10f * lockPulse[c]));
            normal();
        }
        for (int i = 0; i < game->locks[c]; ++i) {
            float x, y;
            lockPos(c, i, x, y);
            pieceart::lock(x, y, 15);
        }
    }
}

void WorkshopScene::drawMarket() {
    auto& dc = DataCenter::get();
    double t = dc.clock;
    bool canTake = playerCanAct() && !holding && !masterMode && (int)game->hand.size() < WorkshopGame::HAND_MAX;
    for (int s = 0; s < 9; ++s) {
        Rect r;
        float a;
        if (!marketDrawRect(s, r, a)) {
            hairline(marketRect(s), line(0.05f), 4);
            continue;
        }
        bool hov = canTake && marketRect(s).contains(dc.mouseX, dc.mouseY);
        if (hov) r.y -= 4;
        if (s == highlightSlot) {   // 對手看中的拼圖
            float p = 0.5f + 0.5f * (float)std::sin(t * 8);
            hairline({r.x - 5, r.y - 5, r.w + 10, r.h + 10}, rgba(196, 112, 92, 0.35f + 0.5f * p), 6);
        }
        drawCard(game->grid[s], r, nullptr, a);
        if (hov) hairline({r.x - 4, r.y - 4, r.w + 8, r.h + 8}, line(0.5f), 6);
    }
}

void WorkshopScene::drawDeck() {
    auto& fc = FontCenter::get();
    Rect d = deckRect();
    int n = (int)game->deck.size();
    if (n > 0) {
        puzzleart::pile(puzzleart::Board::Back, d, std::min(1 + n / 4, 4));
        puzzleart::back(d);
    } else {
        hairline(d, line(0.08f), 4);
    }
    al_draw_text(fc[FontRole::Serif], textMain(), d.x + d.w + 24, d.y + 18, 0, std::to_string(n).c_str());
    spaced(fc[FontRole::Tiny], textSub(), d.x + d.w + 24, d.y + 54, 0, "牌堆", 4);
    if (game->endTriggered && phase == Phase::Play)
        al_draw_text(fc[FontRole::Body], warn(), d.x + d.w + 24, d.y + 74, 0, "最後一輪");
}

void WorkshopScene::drawHand() {
    auto& fc = FontCenter::get();
    auto vh = viewHand();
    for (int i = 0; i < WorkshopGame::HAND_MAX; ++i) {
        Rect r = handRect(i);
        bool hidden = false;
        for (auto& f : flyers)
            if (f.hideHand == i) hidden = true;
        if (i >= (int)vh.size() || hidden) {   // 空位：桌上淡淡的卡位
            hairline(r, line(0.07f), 8);
            continue;
        }
        drawCard(vh[i], r, masterMode ? &game->hand[i] : nullptr);
        if (game->finalTurn || game->stage == Stage::Finishing)   // 未完成會倒扣
            al_draw_text(fc[FontRole::SerifSmall], warn(), r.x + r.w - 16, r.y + r.h - 34, ALLEGRO_ALIGN_RIGHT,
                         ("-" + std::to_string(vh[i].points)).c_str());
    }
}

void WorkshopScene::drawSupply() {
    auto items = supplyLayout();
    auto& dc = DataCenter::get();
    bool can = canHandlePieces() && !holding;
    std::vector<int> lastOf(PIECE_COUNT, -1);
    for (int i = 0; i < (int)items.size(); ++i) lastOf[items[i].type] = i;
    int hov = -1;
    if (can)
        for (int i = (int)items.size() - 1; i >= 0; --i)
            if (items[i].hit.contains(dc.mouseX, dc.mouseY)) { hov = i; break; }
    for (int i = 0; i < (int)items.size(); ++i) {
        auto& it = items[i];
        Shape s = baseShape(it.type);
        float g = typeGlow[it.type];
        if (g > 0 && lastOf[it.type] == i) {   // 剛拿到的拼塊淡淡亮一下
            additive();
            for (auto& c : s.cells)
                al_draw_filled_rounded_rectangle(it.x + c.x * it.cell - 5, it.y + c.y * it.cell - 5, it.x + (c.x + 1) * it.cell + 5,
                                                 it.y + (c.y + 1) * it.cell + 5, 6, 6, rgba(190, 160, 108, 0.07f * std::min(1.f, g)));
            normal();
        }
        float lift = (i == hov) ? 4.f : 0.f;
        pieceart::shape(s, it.type, it.x, it.y - lift, it.cell, 1.f, it.cell * 0.2f);
    }
}

void WorkshopScene::drawAid() {
    auto& fc = FontCenter::get();
    auto& dc = DataCenter::get();
    Rect b = aidRect();
    puzzleart::board(puzzleart::Board::Light, b, 0.4f, 9);
    spaced(fc[FontRole::Tiny], rgb(78, 62, 48), b.x + 24, b.y + 18, 0, "拼塊等級", 5);

    for (int lvl = 1; lvl <= 4; ++lvl) {
        float cy = b.y + 66 + (lvl - 1) * 42.f;
        ALLEGRO_FONT* f = fc[FontRole::SerifSmall];
        al_draw_text(f, ink(), b.x + 30, cy - al_get_font_line_height(f) / 2.f - 1, ALLEGRO_ALIGN_CENTRE, std::to_string(lvl).c_str());
        if (lvl < 4) al_draw_line(b.x + 24, cy + 21, b.x + b.w - 24, cy + 21, rgba(52, 48, 44, 0.08f), 1);
    }
    int hov = aidAt(dc.mouseX, dc.mouseY);
    double t = dc.clock;
    for (int ty = 0; ty < PIECE_COUNT; ++ty) {
        Rect r = aidItemRect(ty);
        bool out = game && game->reserve[ty] <= 0;
        float a = out ? 0.25f : 1.f;
        if (holding) {
            if (!upgradeTarget(ty)) a = 0.25f;
            else {
                float p = 0.5f + 0.5f * (float)std::sin(t * 5);
                hairline({r.x - 6, r.y - 6, r.w + 12, r.h + 12}, rgba(90, 140, 90, 0.4f + 0.5f * p), 3);
            }
        } else if (ty == P1 && playerCanAct() && !masterMode && hov == P1) {
            hairline({r.x - 6, r.y - 6, r.w + 12, r.h + 12}, rgba(52, 48, 44, 0.6f), 3);
        }
        pieceart::shape(baseShape(ty), ty, r.x, r.y + 1.5f, 12, a, 3);
    }
}

void WorkshopScene::drawPile() {
    Rect p = myPileRect();
    int n = (int)game->myPile.size() - flyingTo(1);
    if (n <= 0) {
        hairline(p, line(0.07f), 5);
    } else {
        puzzleart::pile(puzzleart::Board::Light, p, std::min(n, 4));
        drawCard(game->myPile[n - 1], p);
    }
    drawScore(p.cx(), p.y + p.h + 18, game->myPileScore(), "完成", ALLEGRO_ALIGN_CENTRE);
}

void WorkshopScene::drawTokens() {
    auto& fc = FontCenter::get();
    double t = DataCenter::get().clock;
    // 行動：小圓點，用掉就變空心
    spaced(fc[FontRole::Tiny], textSub(), 1002, coinY() - 9, 0, "行動", 4);
    const int dots = config::blockActions;
    const float gap = dots > 1 ? std::min(22.f, 88.f / (dots - 1)) : 0;
    for (int i = 0; i < dots; ++i) {
        float x = 1066 + i * gap, y = coinY();
        bool on = game->stage == Stage::PlayerTurn && i < game->actionsLeft;
        if (on) al_draw_filled_circle(x, y, 6, textMain());
        else al_draw_circle(x, y, 5.5f, line(0.3f), 1);
    }
    // 大師行動的金幣
    float cx = coinX(), cy = coinY();
    bool avail = game->stage == Stage::PlayerTurn && !game->masterUsed;
    if (masterMode) {
        float p = 0.5f + 0.5f * (float)std::sin(t * 5);
        al_draw_filled_circle(cx, cy, 27, rgba(190, 160, 108, 0.12f + 0.08f * p));
    }
    pieceart::medal(cx, cy, 31, avail || masterMode ? 1.f : 0.35f);
    std::string label = masterMode && !tentative.empty() ? "確認" : "大師";
    ALLEGRO_FONT* f = fc[FontRole::Body];
    al_draw_text(f, avail || masterMode ? rgb(84, 52, 18) : line(0.25f), cx, cy - al_get_font_line_height(f) / 2.f - 1,
                 ALLEGRO_ALIGN_CENTRE, label.c_str());

    std::string note;
    if (game->stage == Stage::Finishing) note = "最後修飾：每放一片 -1 分";
    else if (game->finalTurn && game->stage == Stage::PlayerTurn) note = "最後一回合";
    if (!note.empty()) al_draw_text(fc[FontRole::Body], warn(), 1124, 552, ALLEGRO_ALIGN_CENTRE, note.c_str());
}

void WorkshopScene::drawHeld() {
    if (!holding || heldType < 0) return;
    auto& dc = DataCenter::get();
    int hi, ox, oy;
    bool ok;
    if (snapTarget(hi, ox, oy, ok)) {   // 移到拼圖上：吸附到格子，綠 = 可以放、紅 = 不行
        auto vh = viewHand();
        Rect hr = handRect(hi);
        float px, py, cell = cardCell(hr);
        puzzleOrigin(vh[hi], hr, px, py);
        float jx = ok ? 0 : (float)std::sin(dc.clock * 60) * 3 * shake;
        for (auto& c : heldShape.cells) {
            float x = px + (ox + c.x) * cell + jx, y = py + (oy + c.y) * cell;
            al_draw_filled_rectangle(x, y, x + cell, y + cell, ok ? rgba(110, 170, 110, 0.32f) : rgba(196, 92, 80, 0.32f));
        }
        pieceart::shape(heldShape, heldType, px + ox * cell + jx, py + oy * cell - 6, cell, ok ? 0.92f : 0.5f, cell * 0.2f);
    } else {
        float cell = 32;
        float x = dc.mouseX - heldShape.width() * cell / 2, y = dc.mouseY - heldShape.height() * cell / 2;
        pieceart::shape(heldShape, heldType, x, y - 10, cell, 1.f, cell * 0.2f);
    }
}

void WorkshopScene::drawFlyers() {
    // 空中的東西：自己一層陰影（離桌面越高，影子越遠越淡）
    shadow.begin();
    for (auto& f : flyers) {
        float e = easeOut(std::min(1.f, f.t / f.dur));
        Rect r = lerpRect(f.from, f.to, e);
        float h = std::sin(e * (float)ALLEGRO_PI) * 40;
        blackRound(r, 5, 4 + h * 0.3f, 8 + h * 0.4f);
    }
    for (auto& f : pieceFlyers) {
        if (f.t < f.delay) continue;
        float e = easeOut(std::min(1.f, (f.t - f.delay) / f.dur));
        float x = f.x0 + (f.x1 - f.x0) * e, y = f.y0 + (f.y1 - f.y0) * e;
        pieceart::mask(baseShape(f.type).cells, x + 6, y + 10, f.cell);
    }
    if (holding) {
        auto& dc = DataCenter::get();
        int hi, ox, oy;
        bool ok;
        if (!snapTarget(hi, ox, oy, ok)) {
            float cell = 32;
            pieceart::mask(heldShape.cells, dc.mouseX - heldShape.width() * cell / 2 + 12, dc.mouseY - heldShape.height() * cell / 2 + 16,
                           cell);
        }
    }
    shadow.end(0.35f);

    for (auto& f : flyers) {
        float e = easeOut(std::min(1.f, f.t / f.dur));
        Rect r = lerpRect(f.from, f.to, e);
        float h = std::sin(e * (float)ALLEGRO_PI) * 40;
        drawCard(f.card, {r.x, r.y - h, r.w, r.h});
    }
    for (auto& f : pieceFlyers) {
        if (f.t < f.delay) continue;
        float e = easeOut(std::min(1.f, (f.t - f.delay) / f.dur));
        float x = f.x0 + (f.x1 - f.x0) * e, y = f.y0 + (f.y1 - f.y0) * e - std::sin(e * (float)ALLEGRO_PI) * 30;
        if (f.lock) pieceart::lock(x, y, f.cell);
        else pieceart::shape(baseShape(f.type), f.type, x, y, f.cell);
    }
}

void WorkshopScene::fillScoreSheet(ScoreSheet& s) {
    const ALLEGRO_COLOR red = rgb(150, 60, 48);
    auto neg = [](int v) { return v ? "-" + std::to_string(v) : std::string("0"); };
    s.win = game->playerWins();
    s.headline = s.win ? "勝利" : "對手獲勝";
    s.rows = {{"完成拼圖 " + std::to_string(game->myPile.size()) + " 張", "+" + std::to_string(game->myPileScore()), ink(), false},
              {"最後修飾", neg(game->finishingPenalty), red, false},
              {"未完成拼圖 " + std::to_string(game->hand.size()) + " 張", neg(game->unfinishedPenalty()), red, false},
              {"你的總分", std::to_string(game->myScore()), ink(), true},
              {"對手（" + std::to_string(game->oppPile.size()) + " 張）", std::to_string(game->oppScore()), ink(), true}};
    if (game->myScore() == game->oppScore()) s.note = "平手算對手獲勝";
}

// ----- 繪圖：開始畫面與主畫面 -----
void WorkshopScene::drawLogo(float x, float y, float size) { blockMark(x, y, size, indigo()); }

// 開始畫面右半邊：像產品照一樣擺好的拼圖與拼塊（標題和選項由父類別畫）
void WorkshopScene::drawSetupArt() {
    double t = DataCenter::get().clock;

    // 右半邊：像產品照一樣擺好的拼圖與拼塊
    static PuzzleCard hero, side;
    static bool built = false;
    if (!built) {
        built = true;
        auto make = [](std::vector<std::string> rows, int pts, int reward, bool adv) {
            PuzzleCard c;
            c.id = 0; c.points = pts; c.reward = reward; c.advanced = adv;
            c.h = (int)rows.size();
            for (int y = 0; y < c.h; ++y) {
                c.w = std::max(c.w, (int)rows[y].size());
                for (int x = 0; x < (int)rows[y].size(); ++x) c.mask[y][x] = rows[y][x] == '#';
            }
            return c;
        };
        hero = make({"####.", "#..#.", "####", "..##"}, 4, P4T, true);
        hero.place(baseShape(P4I), P4I, 0, 0);
        hero.place(Shape({{0, 0}, {0, 1}}), P2, 0, 1);
        hero.place(Shape({{0, 0}, {1, 0}, {2, 0}}), P3I, 1, 2);
        side = make({"##", "#.", "#."}, 1, P2, false);
        side.place(Shape({{0, 0}}), P1, 1, 0);
    }
    Rect heroR = {700, 120, 250, 300}, sideR = {980, 300, 150, 180};
    struct Deco { int type; float x, y; int rot; };
    static const Deco deco[] = {{P4L, 1010, 150, 1}, {P3L, 760, 500, 0}, {P1, 880, 470, 0}, {P4S, 1150, 520, 0}, {P1, 1180, 250, 0}};
    float bob = 3 * (float)std::sin(t * 1.2);

    shadow.begin();
    blackRound(heroR, 8, 4, 10);
    blackRound(sideR, 6, 3, 7);
    for (auto& d : deco) {
        Shape s = baseShape(d.type);
        for (int i = 0; i < d.rot; ++i) s = s.rotated();
        pieceart::mask(s.cells, d.x + 4, d.y + 7, 30);
    }
    // 正要放進拼圖的拼塊（懸在它的位置上方）
    Shape floating({{0, 0}, {0, 1}, {0, 2}});
    float fpx, fpy, fcell = puzzleart::cellSize(sideR);
    puzzleart::origin(side, sideR, fpx, fpy);
    fpx -= 16;   // 往左上偏一點，看得出還沒放下去
    float fy = fpy - 8 + bob;
    pieceart::mask(floating.cells, fpx + 12, fy + 20, fcell);
    shadow.end(0.55f);

    puzzleart::card(hero, heroR);
    puzzleart::card(side, sideR);
    for (auto& d : deco) {
        Shape s = baseShape(d.type);
        for (int i = 0; i < d.rot; ++i) s = s.rotated();
        pieceart::shape(s, d.type, d.x, d.y, 30);
    }
    pieceart::shape(floating, P3I, fpx, fy, fcell, 1.f, fcell * 0.2f);
}

// 桌面：稍微壓暗一點，淺色的拼圖板才跳得出來
void WorkshopScene::drawBackground() {
    imageTinted(pieceart::art("table"), {-60, -20, DataCenter::W * 1.12f, DataCenter::H * 1.12f}, rgb(236, 226, 212));   // 放大一點，木板接縫才會避開文字
    al_draw_filled_rectangle(0, 0, DataCenter::W, DataCenter::H, rgba(228, 205, 168, 0.3f));   // 木紋淡一點，字才清楚
}

// 桌上的所有東西（畫在桌面圖層上；這時滑鼠座標已經是桌面座標）
void WorkshopScene::drawPlay() {
    auto& dc = DataCenter::get();
    drawShadows();

    drawOpponent();
    drawDeck();
    drawLocks();
    drawMarket();
    drawHand();
    drawAid();
    drawPile();
    drawSupply();
    drawTokens();
    drawPlayButtons();

    drawFlyers();
    for (auto& o : fx) o->draw();   // 多型：Particle / FloatingText 各自畫自己
    drawHeld();

    // 只在需要時出現的一句說明
    if (!busy() && !rules->isOpen()) {
        int a = aidAt(dc.mouseX, dc.mouseY);
        if (coinAt(dc.mouseX, dc.mouseY) && game->stage == Stage::PlayerTurn) {
            if (masterMode) tooltip(tentative.empty() ? "每張拼圖各放一片，再點一次確認" : "點擊確認 · 右鍵取消");
            else if (!game->masterUsed) tooltip("大師行動：每張拼圖各放一片，只算一個行動");
        } else if (a >= 0 && holding && upgradeTarget(a)) {
            tooltip(std::string("換成「") + pieceInfo(a).name + "」");
        } else if (a == P1 && !holding && playerCanAct() && !masterMode) {
            tooltip("拿一個單格");
        } else if (a >= 0 && !holding && playerCanAct()) {
            tooltip("升級：拿起你的拼塊，放到這裡交換");
        } else if (holding && handAt(dc.mouseX, dc.mouseY) < 0 && aidAt(dc.mouseX, dc.mouseY) < 0) {
            tooltip("右鍵 / R 旋轉 · F 翻面");
        }
    }
}

std::unique_ptr<Scene> createWorkshopScene() {
    SoundCenter::get().music(SoundFX::BlockMusic);
    return std::make_unique<WorkshopScene>();
}
