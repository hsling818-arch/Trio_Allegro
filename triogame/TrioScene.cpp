#include "TrioScene.h"
#include "../core/Config.h"
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"
#include "../core/SoundCenter.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

using namespace gfx;

namespace {
const int W = 1280;
const int H = 720;
const float PI = 3.14159265f;

// ---- 3D 場景 ----
const float CARD_W = 1.0f, CARD_LEN = 1.4f;
const float TABLE_SCALE = 1.18f;            // 中央牌大小
const float HUMAN_SCALE = 1.32f;            // 自己手牌大小
const float HUMAN_PITCH = 0.95f;            // 自己手牌立起角度（弧度）
const float HUMAN_Y = -3.95f;
const float TABLE_CX = 0.f, TABLE_CY = 0.4f, TABLE_RX = 11.8f, TABLE_RY = 6.6f;
const Vec3 LIGHT(-0.27f, 0.31f, 0.91f);     // 光源方向（左上後方）

// ---- 節奏（秒），會再乘上「遊戲節奏」倍率 ----
const double INTRO_TIME = 1.3;     // 換人時的橫幅
const double SPEED_MUL[3] = {1.5, 1.0, 0.6};
const double DEAL_STEP = 0.055;
const double DEAL_FLIGHT = 0.45;
const double FLY_TIME = 0.8;

float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
bool sameKey(const MemoryKey& a, const MemoryKey& b) {
    return a.type == b.type && a.playerIdx == b.playerIdx && a.cardIdx == b.cardIdx;
}

ALLEGRO_COLOR avatarColor(int i) {
    static const int c[6][3] = {{255, 196, 64}, {64, 196, 255}, {255, 104, 150}, {130, 230, 110}, {190, 130, 255}, {255, 140, 70}};
    return rgb(c[i % 6][0], c[i % 6][1], c[i % 6][2]);
}

}  // namespace

TrioScene::TrioScene()
    : fontTitle(FontCenter::get()[FontRole::Title]), fontBig(FontCenter::get()[FontRole::Big]),
      fontMid(FontCenter::get()[FontRole::Mid]), fontSmall(FontCenter::get()[FontRole::Small]),
      fontTiny(FontCenter::get()[FontRole::Tiny]), fontHuge(FontCenter::get()[FontRole::Huge]),
      sfx(SoundCenter::get().raw()),
      phase(TrioPhase::Menu), mouseX(0), mouseY(0), clock(0), sceneTime(0),
      setupAIs(2), setupDiff(1), setupSpeed(1),
      hoverValid(false), hoverKey{-1, -1, -1}, lastTurnMarker(-1), lastFlipCount(0), introTimer(0),
      aiPhase(0), aiTimer(0), aiHasTarget(false), aiTarget{-1, -1, -1},
      wasResolving(false), resolveTimer(0), resolveElapsed(0), lastResolveSuccess(false), lastResolveValue(0),
      shakeTimer(0), showChain(false), toastTime(0), winner(-1), hideTrioPlayer(-1), winFxTimer(0) {
    art.build();   // 卡牌貼圖：進入 Trio 時才產生
    cam.lookAt(Vec3(0, -11.2f, 11.6f), Vec3(0, 0.75f, 0), 38.f, (float)W, (float)H);
}

TrioScene::~TrioScene() { art.destroy(); }

void TrioScene::onMouseDown(float x, float y, int button) {
    if (button == 1) onClick(x, y);
}

// ----- 流程控制 -----
double TrioScene::pace(double base) const { return base * SPEED_MUL[setupSpeed]; }

void TrioScene::startNewGame() {
    game = GameManager(1, setupAIs, setupDiff);
    phase = TrioPhase::Dealing;
    sceneTime = 0;
    winner = -1;
    showChain = false;
    anims.clear();
    fx.clear();
    flyers.clear();
    hideTrioPlayer = -1;
    lastFlipCount = 0;   // 發牌階段借用：已播放的發牌音效數
}

void TrioScene::enterPlaying() {
    phase = TrioPhase::Playing;
    sceneTime = 0;
    lastTurnMarker = -1;
    lastFlipCount = 0;
    wasResolving = false;
    showChain = false;
    hoverValid = false;
    aiHasTarget = false;
    anims.clear();
    flyers.clear();
    hideTrioPlayer = -1;
}

double TrioScene::dealDuration() const {
    int n = 0;
    for (const auto& p : game.players) n += (int)p.hand.size();
    n += (int)game.tableCards.size();
    return n * DEAL_STEP + DEAL_FLIGHT + 0.35;
}

void TrioScene::showToast(const std::string& s) {
    toast = s;
    toastTime = 2.4;
}

bool TrioScene::canHumanAct() const {
    if (phase != TrioPhase::Playing || game.players.empty()) return false;
    if (game.players[game.currentPlayerIndex].isAI || config::autoPlay) return false;
    return !game.resolving && !showChain && flyers.empty();
}

void TrioScene::checkGameEnd() {
    checkWinner();
    if (phase == TrioPhase::Ending) config::autoPlay = config::fastForward = false;
}

void TrioScene::checkWinner() {
    for (int i = 0; i < (int)game.players.size(); ++i) {
        if (game.checkWin(i)) {
            winner = i;
            phase = TrioPhase::Ending;
            sceneTime = 0;
            winFxTimer = 0;
            if (i == humanIndex()) {
                sfx.play(SoundFX::Win);
                for (int k = 0; k < 5; ++k) ::spawnConfetti(fx, 200.f + k * 220, 380, 40, 1.3f);
            } else {
                sfx.play(SoundFX::Fail);
            }
            return;
        }
    }
    if (!game.hasCardsLeft()) {
        winner = -1;
        phase = TrioPhase::Ending;
        sceneTime = 0;
    }
}

void TrioScene::update(double dt) {
    clock += dt;
    sceneTime += dt;
    if (toastTime > 0) toastTime -= dt;
    mouseX = DataCenter::get().mouseX;   // 滑鼠位置統一由 DataCenter 提供
    mouseY = DataCenter::get().mouseY;

    if (config::autoPlay && (phase == TrioPhase::Menu || phase == TrioPhase::Setup)) startNewGame();
    if (phase == TrioPhase::Dealing) {
        int total = 0;
        for (const auto& p : game.players) total += (int)p.hand.size();
        total += (int)game.tableCards.size();
        while ((int)lastFlipCount < total && sceneTime >= lastFlipCount * DEAL_STEP) {
            if (lastFlipCount % 2 == 0) sfx.play(SoundFX::Deal, 0.55f, 0.9f + 0.25f * frand());
            lastFlipCount++;
        }
        if (sceneTime >= dealDuration()) enterPlaying();
    }
    if (phase == TrioPhase::Playing) updatePlaying(dt);
    updateEffects(dt);
}

void TrioScene::updatePlaying(double dt) {
    // ---- 1. 卡牌動畫追上目標狀態 ----
    std::vector<CardEnt> targets = buildEntities();
    float kPos = 1 - (float)std::exp(-dt * 9), kFlip = 1 - (float)std::exp(-dt * 8), kLift = 1 - (float)std::exp(-dt * 12);
    for (const auto& e : targets) {
        CardAnim& a = anims[e.key];
        if (!a.init) {
            a.pos = e.pos; a.flip = e.flip; a.pitch = e.pitch; a.lift = e.lift; a.init = true;
        } else {
            a.pos = lerp(a.pos, e.pos, kPos);
            a.flip += (e.flip - a.flip) * kFlip;
            a.pitch += (e.pitch - a.pitch) * kFlip;
            a.lift += (e.lift - a.lift) * kLift;
        }
    }

    // ---- 2. 滑鼠停在哪張可點的牌上 ----
    bool prevHover = hoverValid;
    MemoryKey prevKey = hoverKey;
    hoverValid = false;
    if (canHumanAct()) {
        std::vector<CardEnt> ents = buildEntities();
        for (auto& e : ents) {
            auto it = anims.find(e.key);
            if (it != anims.end()) { e.pos = it->second.pos; e.flip = it->second.flip; e.pitch = it->second.pitch; e.lift = it->second.lift; }
            e.depth = cam.depthOf(cardCenter(e));
        }
        std::stable_sort(ents.begin(), ents.end(), [](const CardEnt& a, const CardEnt& b) { return a.depth > b.depth; });
        for (int i = (int)ents.size() - 1; i >= 0; --i) {
            if (ents[i].clickable && hitCard(ents[i], mouseX, mouseY)) { hoverValid = true; hoverKey = ents[i].key; break; }
        }
    }
    if (hoverValid && (!prevHover || !sameKey(prevKey, hoverKey))) sfx.play(SoundFX::Hover, 0.6f);
    if (!flyers.empty()) return;   // 收牌動畫播完才換人

    // ---- 3. 換人 ----
    if (game.turnCount != lastTurnMarker) {
        lastTurnMarker = game.turnCount;
        introTimer = pace(INTRO_TIME);
        aiPhase = 0;
        aiTimer = pace(config::trioThink);
        aiHasTarget = false;
        lastFlipCount = 0;
        if (!game.players[game.currentPlayerIndex].isAI) sfx.play(SoundFX::Turn);
    }

    // ---- 4. 新翻開的牌 → 音效 ----
    if (game.currentTurnFlipped.size() > lastFlipCount) {
        lastFlipCount = game.currentTurnFlipped.size();
        sfx.play(SoundFX::Flip);
        const auto& f = game.currentTurnFlipped;
        if (f.size() == 2 && f[0].value == f[1].value) sfx.play(SoundFX::Match, 0.8f);
    }

    // ---- 5. 結果展示 ----
    if (game.resolving) {
        if (!wasResolving) {
            wasResolving = true;
            resolveTimer = pace(config::trioResolve);
            resolveElapsed = 0;
            lastResolveSuccess = game.pendingSuccess;
            lastResolveValue = game.currentTurnFlipped.empty() ? 0 : game.currentTurnFlipped[0].value;
            if (lastResolveSuccess) {
                sfx.play(SoundFX::Trio);
                for (const auto& e : buildEntities()) {
                    if (!e.inTurn) continue;
                    CardEnt a = e;
                    auto it = anims.find(e.key);
                    if (it != anims.end()) { a.pos = it->second.pos; a.lift = it->second.lift; a.flip = it->second.flip; a.pitch = it->second.pitch; }
                    float x, y;
                    if (cam.project(cardCenter(a), x, y)) {
                        ::spawnConfetti(fx, x, y, 34, 1.f);
                        spawnSparks(fx, x, y, 14, CardArt::color(e.value));
                    }
                }
            } else {
                sfx.play(SoundFX::Fail);
                shakeTimer = 0.55;
            }
        }
        resolveTimer -= dt;
        resolveElapsed += dt;
        if (resolveTimer <= 0) finishResolve();
        return;
    }
    wasResolving = false;

    if (showChain) return;   // 查看對照表時暫停

    const Player& cur = game.players[game.currentPlayerIndex];
    bool byComputer = cur.isAI || config::autoPlay;   // 自動展示時，玩家的回合也由電腦操作
    if (introTimer > 0) {
        introTimer -= dt;
        if (byComputer) return;
    }

    // ---- 6. AI：思考 → 標出目標 → 翻牌 ----
    if (byComputer) {
        aiTimer -= dt;
        if (aiTimer > 0) return;
        if (aiPhase == 0) {
            if (game.planAIStep(aiTarget)) {
                aiHasTarget = true;
                aiPhase = 1;
                aiTimer = pace(config::trioAim);
                sfx.play(SoundFX::Aim, 0.7f);
            } else {
                game.aiGiveUp();
            }
        } else {
            size_t before = game.currentTurnFlipped.size();
            game.executeAIAction(aiTarget);
            aiHasTarget = false;
            aiPhase = 0;
            aiTimer = pace(config::trioAfter);
            if (game.currentTurnFlipped.size() == before && !game.resolving) game.aiGiveUp();
        }
    }
}

// 結果展示完畢：成功就把三張牌飛向得主，再交給 GameManager 收牌 / 蓋牌並換人
void TrioScene::finishResolve() {
    int who = game.currentPlayerIndex;
    if (game.pendingSuccess) {
        Vec3 to = (who == humanIndex()) ? Vec3(-7.6f, -5.6f, 0.6f)
                                        : seatAnchor(who) + Vec3(0, aiCardScale() * CARD_LEN * 0.5f + 0.7f, 0.4f);
        std::map<int, std::vector<int>> removed;
        float delay = 0;
        for (const auto& f : game.currentTurnFlipped) {
            MemoryKey key = {f.type, f.type == 0 ? 0 : f.playerIdx, f.cardIdx};
            Vec3 from;
            float sc = TABLE_SCALE;
            auto it = anims.find(key);
            if (it != anims.end()) from = it->second.pos + Vec3(0, 0, it->second.lift);
            if (f.type == 1) sc = (f.playerIdx == humanIndex()) ? HUMAN_SCALE : aiCardScale();
            flyers.push_back({from, to, f.value, clock, sc, delay});
            delay += 0.12f;
            if (f.type == 0) anims.erase(key);
            else removed[f.playerIdx].push_back(f.cardIdx);
        }
        // 手牌被抽走後索引左移：動畫狀態跟著搬，避免畫面跳動
        for (auto& pr : removed) {
            int p = pr.first;
            const std::vector<int>& R = pr.second;
            int n = (int)game.players[p].hand.size();
            std::map<int, CardAnim> keep;
            for (int i = 0; i < n; ++i) {
                if (std::find(R.begin(), R.end(), i) != R.end()) continue;
                int shift = 0;
                for (int r : R) if (r < i) shift++;
                auto it = anims.find({1, p, i});
                if (it != anims.end()) keep[i - shift] = it->second;
            }
            for (int i = 0; i < n; ++i) anims.erase({1, p, i});
            for (auto& kv : keep) anims[{1, p, kv.first}] = kv.second;
        }
        hideTrioPlayer = who;
    }
    game.finishTurn();
    wasResolving = false;
    if (flyers.empty()) checkGameEnd();   // 有收牌動畫時，等牌飛到再判定勝負
}

void TrioScene::updateEffects(double dt) {
    // 粒子是 Object：各自 update，死掉的移除（多型）
    for (auto& o : fx) o->update(dt);
    fx.erase(std::remove_if(fx.begin(), fx.end(), [](const std::unique_ptr<Object>& o) { return !o->isAlive(); }), fx.end());

    if (!flyers.empty()) {
        bool allDone = true;
        for (const auto& f : flyers) if (clock - f.start - f.delay < FLY_TIME) allDone = false;
        if (allDone) {
            float x, y;
            if (cam.project(flyers[0].to, x, y)) spawnSparks(fx, x, y, 20, rgb(255, 220, 120));
            sfx.play(SoundFX::Click, 0.6f, 1.3f);
            flyers.clear();
            hideTrioPlayer = -1;
            if (phase == TrioPhase::Playing) checkGameEnd();
        }
    }
    if (shakeTimer > 0) shakeTimer -= dt;

    if (phase == TrioPhase::Ending && winner >= 0 && sceneTime < 8) {
        winFxTimer -= dt;
        if (winFxTimer <= 0) {
            winFxTimer = winner == humanIndex() ? 0.08 : 0.3;
            ::spawnConfetti(fx, frand() * W, -20, 3, 0.25f);
        }
    }
}

void TrioScene::onKey(int keycode) {
    if (keycode == ALLEGRO_KEY_SPACE && phase == TrioPhase::Playing && game.resolving && resolveElapsed > 0.4) {
        resolveTimer = 0;
        return;
    }
    if (keycode != ALLEGRO_KEY_ESCAPE) return;
    if (phase == TrioPhase::Playing) showChain = false;
    else if (phase == TrioPhase::About || phase == TrioPhase::Setup) phase = TrioPhase::Menu;
    else if (phase == TrioPhase::Menu) DataCenter::get().changeScene(createHubScene());
}

void TrioScene::onClick(float x, float y) {
    switch (phase) {
    case TrioPhase::Menu:
        for (int i = 0; i < 4; ++i) if (menuButton(i).contains(x, y)) sfx.play(SoundFX::Click);
        if (menuButton(0).contains(x, y)) { phase = TrioPhase::Setup; sceneTime = 0; }
        else if (menuButton(1).contains(x, y)) {
            if (game.loadGame("Trio")) {
                setupAIs = (int)game.players.size() - 1;
                for (auto& p : game.players) if (p.isAI) { setupDiff = p.difficulty; break; }
                fx.clear();
                enterPlaying();
            } else {
                showToast("找不到存檔，或存檔格式錯誤");
            }
        }
        else if (menuButton(2).contains(x, y)) { phase = TrioPhase::About; sceneTime = 0; }
        else if (menuButton(3).contains(x, y)) DataCenter::get().changeScene(createHubScene());   // 回到合集
        break;

    case TrioPhase::Setup:
        for (int i = 0; i < 4; ++i) if (setupAIButton(i).contains(x, y)) { setupAIs = i + 2; sfx.play(SoundFX::Click); }
        for (int i = 0; i < 2; ++i) if (setupDiffButton(i).contains(x, y)) { setupDiff = i + 1; sfx.play(SoundFX::Click); }
        for (int i = 0; i < 3; ++i) if (setupSpeedButton(i).contains(x, y)) { setupSpeed = i; sfx.play(SoundFX::Click); }
        if (setupStart().contains(x, y)) { sfx.play(SoundFX::Click); startNewGame(); }
        if (setupBack().contains(x, y)) { sfx.play(SoundFX::Click); phase = TrioPhase::Menu; }
        break;

    case TrioPhase::About:
        if (Rect{640 - 120.f, 652, 240, 50}.contains(x, y)) { sfx.play(SoundFX::Click); phase = TrioPhase::Menu; }
        break;

    case TrioPhase::Dealing:
        enterPlaying();   // 點一下跳過發牌動畫
        break;

    case TrioPhase::Playing: {
        if (showChain) { showChain = false; return; }
        if (topButton(0).contains(x, y)) { sfx.play(SoundFX::Click); showChain = true; return; }
        if (topButton(1).contains(x, y)) {
            bool ok = canHumanAct() && game.turnState == 0;
            if (!ok) showToast("只能在你的回合、翻牌前存檔");
            else if (game.saveGame("Trio")) { sfx.play(SoundFX::Click); showToast("已存檔！"); }
            else showToast("存檔失敗");
            return;
        }
        if (topButton(2).contains(x, y)) { sfx.setMuted(!sfx.isMuted()); sfx.play(SoundFX::Click); return; }
        if (topButton(3).contains(x, y)) { sfx.play(SoundFX::Click); phase = TrioPhase::Menu; return; }

        // 結果展示中：點一下直接進下一步
        if (game.resolving) {
            if (resolveElapsed > 0.4) resolveTimer = 0;
            return;
        }
        if (!canHumanAct()) return;

        // 直接點發光的牌
        std::vector<CardEnt> ents = buildEntities();
        for (auto& e : ents) {
            auto it = anims.find(e.key);
            if (it != anims.end()) { e.pos = it->second.pos; e.flip = it->second.flip; e.pitch = it->second.pitch; e.lift = it->second.lift; }
            e.depth = cam.depthOf(cardCenter(e));
        }
        std::stable_sort(ents.begin(), ents.end(), [](const CardEnt& a, const CardEnt& b) { return a.depth > b.depth; });
        for (int i = (int)ents.size() - 1; i >= 0; --i) {
            const CardEnt& e = ents[i];
            if (!e.clickable || !hitCard(e, x, y)) continue;
            if (e.key.type == 0) game.flipTableCard(e.key.cardIdx);
            else game.requestShowCard(e.key.playerIdx, e.isMax && !e.isMin);
            hoverValid = false;
            return;
        }
        break;
    }

    case TrioPhase::Ending:
        if (sceneTime < 0.6) return;
        if (endRestart().contains(x, y)) { sfx.play(SoundFX::Click); startNewGame(); }
        else if (endMenu().contains(x, y)) { sfx.play(SoundFX::Click); phase = TrioPhase::Menu; fx.clear(); }
        break;
    }
}

// ----- 3D 版面配置 -----
int TrioScene::humanIndex() const {
    for (int i = 0; i < (int)game.players.size(); ++i) if (!game.players[i].isAI) return i;
    return 0;
}

std::vector<int> TrioScene::aiIndices() const {
    std::vector<int> v;
    int h = humanIndex();
    for (int i = 0; i < (int)game.players.size(); ++i) if (i != h) v.push_back(i);
    return v;
}

float TrioScene::aiCardScale() const {
    int n = (int)game.players.size() - 1;
    return n <= 2 ? 1.1f : n == 3 ? 1.0f : n == 4 ? 0.95f : 0.9f;
}

// 每位玩家在桌上的座位（電腦玩家沿著桌子遠端排成弧形）
Vec3 TrioScene::seatAnchor(int pIdx) const {
    if (pIdx == humanIndex()) return Vec3(0, HUMAN_Y, 0);
    std::vector<int> ais = aiIndices();
    int n = (int)ais.size(), k = 0;
    for (int i = 0; i < n; ++i) if (ais[i] == pIdx) k = i;
    static const float XSPAN[6] = {0, 0, 7.0f, 7.6f, 8.6f, 9.2f};
    float t = (k + 0.5f) / n;
    float x = (t - 0.5f) * 2 * XSPAN[n < 6 ? n : 5];
    float d = std::fabs(t - 0.5f) * 2;
    return Vec3(x, 4.2f - 1.6f * d * d, 0);
}

Vec3 TrioScene::tableSlot(int idx) const {
    int t = (int)game.tableCards.size();
    if (t <= 0) t = 1;
    int perRow = t > 5 ? (t + 1) / 2 : t;
    int rows = (t + perRow - 1) / perRow;
    int r = idx / perRow, c = idx % perRow;
    int inRow = std::min(perRow, t - r * perRow);
    return Vec3((c - (inRow - 1) / 2.f) * 1.42f, 0.45f + ((rows - 1) / 2.f - r) * 1.86f, 0.01f);
}

void TrioScene::cardTarget(const MemoryKey& k, bool faceUp, Vec3& pos, float& flip, float& pitch, float& scale) const {
    if (k.type == 0) {
        pos = tableSlot(k.cardIdx);
        flip = faceUp ? 0 : PI;
        pitch = 0;
        scale = TABLE_SCALE;
        return;
    }
    int n = (int)game.players[k.playerIdx].hand.size();
    float mid = (n - 1) / 2.f;
    if (k.playerIdx == humanIndex()) {
        float spacing = HUMAN_SCALE * CARD_W * (n >= 8 ? 0.93f : 1.02f);
        float x = (k.cardIdx - mid) * spacing;
        scale = HUMAN_SCALE;
        flip = 0;   // 自己的牌自己永遠看得到
        if (!faceUp) {
            pos = Vec3(x, HUMAN_Y, std::sin(HUMAN_PITCH) * CARD_LEN * HUMAN_SCALE * 0.5f + 0.06f);
            pitch = HUMAN_PITCH;
        } else {   // 被公開 → 攤在桌面上給大家看
            pos = Vec3(x * 0.92f, HUMAN_Y + 1.6f, 0.04f);
            pitch = 0;
        }
        return;
    }
    Vec3 a = seatAnchor(k.playerIdx);
    scale = aiCardScale();
    float spacing = scale * CARD_W * 0.62f;
    pos = Vec3(a.x + (k.cardIdx - mid) * spacing, a.y, 0.02f + k.cardIdx * 0.006f);
    pitch = 0;
    flip = faceUp ? 0 : PI;
    if (faceUp) { pos.y -= 0.5f * scale; pos.z += 0.22f; }   // 公開的牌往前推，不被旁邊的牌擋住
}

std::vector<CardEnt> TrioScene::buildEntities() const {
    std::vector<CardEnt> v;
    bool can = canHumanAct();
    float shake = shakeTimer > 0 ? (float)(shakeTimer / 0.55) : 0.f;
    bool failing = game.resolving && !game.pendingSuccess;

    auto finish = [&](CardEnt& e) {
        if (config::invincible) e.flip = 0;   // 無敵：看得到所有的牌
        for (const auto& f : game.currentTurnFlipped) {
            if (f.type == e.key.type && f.cardIdx == e.key.cardIdx && (f.type == 0 || f.playerIdx == e.key.playerIdx)) e.inTurn = true;
        }
        e.aimed = aiHasTarget && aiTarget.type == e.key.type && aiTarget.cardIdx == e.key.cardIdx &&
                  (aiTarget.type == 0 || aiTarget.playerIdx == e.key.playerIdx);
        bool hov = hoverValid && sameKey(hoverKey, e.key);
        e.lift = 0;
        if (e.clickable) e.lift = 0.1f + (hov ? 0.16f : 0.f);
        if (e.aimed) e.lift = 0.32f;
        if (e.inTurn) e.lift = 0.08f;
        if (e.inTurn && failing && shake > 0) e.pos.x += std::sin((float)clock * 55) * 0.09f * shake;
        v.push_back(e);
    };

    for (int i = 0; i < (int)game.tableCards.size(); ++i) {
        const Card& c = game.tableCards[i];
        if (c.isRemoved) continue;
        CardEnt e;
        e.key = {0, 0, i};
        e.value = c.value;
        cardTarget(e.key, c.isFaceUp, e.pos, e.flip, e.pitch, e.scale);
        e.clickable = can && !c.isFaceUp;
        finish(e);
    }
    for (int p = 0; p < (int)game.players.size(); ++p) {
        const Player& pl = game.players[p];
        int minI = game.getPlayerCurrentMinIdx(p), maxI = game.getPlayerCurrentMaxIdx(p);
        for (int i = 0; i < (int)pl.hand.size(); ++i) {
            CardEnt e;
            e.key = {1, p, i};
            e.value = pl.hand[i].value;
            cardTarget(e.key, pl.hand[i].isFaceUp, e.pos, e.flip, e.pitch, e.scale);
            e.isMin = (i == minI);
            e.isMax = (i == maxI);
            e.clickable = can && !pl.hand[i].isFaceUp && (e.isMin || e.isMax);
            finish(e);
        }
    }
    return v;
}

// 卡牌座標軸：U = 寬、V = 高（牌的上方）、N = 法線（牌面朝向）
void TrioScene::cardFrame(const CardEnt& e, Vec3& U, Vec3& V, Vec3& N) const {
    float cp = std::cos(e.pitch), sp = std::sin(e.pitch);
    Vec3 U0(1, 0, 0), V0(0, cp, sp), N0(0, -sp, cp);
    float cf = std::cos(e.flip), sf = std::sin(e.flip);
    U = U0 * cf + N0 * sf;
    N = N0 * cf - U0 * sf;
    V = V0;
}

Vec3 TrioScene::cardCenter(const CardEnt& e) const {
    float arc = std::fmax(0.f, std::sin(e.flip)) * 0.6f * e.scale;   // 翻牌時往上彈起
    return e.pos + Vec3(0, 0, e.lift + arc);
}

bool TrioScene::projectCard(const CardEnt& e, float sx[4], float sy[4], float grow) const {
    Vec3 U, V, N;
    cardFrame(e, U, V, N);
    Vec3 C = cardCenter(e);
    float hw = 0.5f * CARD_W * e.scale * grow, hh = 0.5f * CARD_LEN * e.scale * grow;
    const float S[4] = {-1, 1, 1, -1}, T[4] = {1, 1, -1, -1};
    for (int i = 0; i < 4; ++i)
        if (!cam.project(C + U * (S[i] * hw) + V * (T[i] * hh), sx[i], sy[i])) return false;
    return true;
}

bool TrioScene::hitCard(const CardEnt& e, float px, float py) const {
    float sx[4], sy[4];
    if (!projectCard(e, sx, sy)) return false;
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        float c = (sx[j] - sx[i]) * (py - sy[i]) - (sy[j] - sy[i]) * (px - sx[i]);
        if (c > 0) pos++; else if (c < 0) neg++;
    }
    return pos == 0 || neg == 0;
}

bool TrioScene::cardTopScreen(const CardEnt& e, float& x, float& y) const {
    Vec3 U, V, N;
    cardFrame(e, U, V, N);
    return cam.project(cardCenter(e) + V * (0.5f * CARD_LEN * e.scale) + Vec3(0, 0, 0.1f), x, y);
}

// ----- 2D 繪圖工具 -----
void TrioScene::drawPanel(const Rect& r, float alpha) {
    al_draw_filled_rounded_rectangle(r.x + 4, r.y + 7, r.x + r.w + 4, r.y + r.h + 7, 16, 16, rgba(0, 0, 0, 0.35f * alpha));
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 16, 16, rgba(22, 12, 40, alpha));
    al_draw_filled_rounded_rectangle(r.x + 2, r.y + 2, r.x + r.w - 2, r.y + r.h * 0.45f, 14, 14, rgba(255, 255, 255, 0.04f * alpha));
    al_draw_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 16, 16, rgba(244, 204, 96, 0.55f * alpha), 2);
}

void TrioScene::drawButton(const Rect& r, const std::string& label, bool selected, bool enabled) {
    bool hover = enabled && r.contains(mouseX, mouseY);
    float lift = hover ? 2.f : 0.f;
    float x1 = r.x, y1 = r.y - lift, x2 = r.x + r.w, y2 = r.y + r.h - lift;
    float rad = std::fmin(16.f, r.h / 2);
    al_draw_filled_rounded_rectangle(x1 + 2, y1 + 5 + lift, x2 + 2, y2 + 5 + lift, rad, rad, rgba(0, 0, 0, 0.4f));
    ALLEGRO_COLOR fill = selected ? rgb(250, 190, 50) : (hover ? rgb(126, 66, 190) : rgb(64, 34, 104));
    if (!enabled) fill = rgb(60, 56, 70);
    al_draw_filled_rounded_rectangle(x1, y1, x2, y2, rad, rad, fill);
    float band = r.h * 0.46f;
    al_draw_filled_rounded_rectangle(x1 + 4, y1 + 3, x2 - 4, y1 + 3 + band, band / 2, band / 2, rgba(255, 255, 255, selected ? 0.22f : 0.08f));
    al_draw_rounded_rectangle(x1, y1, x2, y2, rad, rad,
                              (hover || selected) ? rgb(255, 228, 140) : rgba(244, 204, 96, 0.5f), hover ? 2.5f : 1.5f);
    ALLEGRO_FONT* f = r.h >= 50 ? fontMid : fontSmall;
    Rect rr = {x1, y1, r.w, r.h};
    textCentered(f, selected ? rgb(60, 30, 0) : (enabled ? rgb(255, 248, 235) : rgb(140, 136, 150)), rr, label);
}

void TrioScene::drawMiniCard(float x, float y, float w, int value, float alpha) {
    float h = w * 1.4f;
    al_draw_filled_rounded_rectangle(x + 1.5f, y + 2.5f, x + w + 1.5f, y + h + 2.5f, w * 0.12f, w * 0.12f, rgba(0, 0, 0, 0.35f * alpha));
    ALLEGRO_BITMAP* b = value > 0 ? art.face(value) : art.back();
    al_draw_tinted_scaled_bitmap(b, al_map_rgba_f(alpha, alpha, alpha, alpha), 0, 0, CardArt::TW, CardArt::TH, x, y, w, h, 0);
}

// ----- 3D 繪圖 -----
void TrioScene::drawBackdrop() {
    al_clear_to_color(rgb(10, 7, 18));
    image(ImageCenter::get().get("assets/trio/backdrop.png"), {0, 0, (float)W, (float)H});
}

void TrioScene::drawWorldQuad(ALLEGRO_BITMAP* tex, const Vec3& c, float hw, float hh, ALLEGRO_COLOR col, bool glow) {
    Vec3 P[4] = {Vec3(c.x - hw, c.y + hh, c.z), Vec3(c.x + hw, c.y + hh, c.z), Vec3(c.x + hw, c.y - hh, c.z), Vec3(c.x - hw, c.y - hh, c.z)};
    float tw = (float)al_get_bitmap_width(tex), th = (float)al_get_bitmap_height(tex);
    const float U[4] = {0, tw, tw, 0}, V[4] = {0, 0, th, th};
    ALLEGRO_VERTEX v[4];
    for (int i = 0; i < 4; ++i) {
        if (!cam.project(P[i], v[i].x, v[i].y)) return;
        v[i].z = 0; v[i].u = U[i]; v[i].v = V[i]; v[i].color = col;
    }
    ALLEGRO_VERTEX tri[6] = {v[0], v[1], v[2], v[0], v[2], v[3]};
    if (glow) additive();
    al_draw_prim(tri, nullptr, tex, 0, 6, ALLEGRO_PRIM_TRIANGLE_LIST);
    if (glow) normal();
}

void TrioScene::drawTable(bool withSlots) {
    const int SEG = 128;
    auto ep = [](float a, float s, float z) {
        return Vec3(TABLE_CX + std::cos(a) * TABLE_RX * s, TABLE_CY + std::sin(a) * TABLE_RY * s, z);
    };
    std::vector<ALLEGRO_VERTEX> vs;
    vs.reserve(SEG * 80);
    auto pv = [&](const Vec3& p, ALLEGRO_COLOR c) {
        ALLEGRO_VERTEX v;
        cam.project(p, v.x, v.y);
        v.z = 0; v.u = v.v = 0; v.color = c;
        vs.push_back(v);
    };
    auto quad = [&](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                    ALLEGRO_COLOR ca, ALLEGRO_COLOR cb, ALLEGRO_COLOR cc, ALLEGRO_COLOR cd) {
        pv(a, ca); pv(b, cb); pv(c, cc);
        pv(a, ca); pv(c, cc); pv(d, cd);
    };
    const float RIM = 1.075f, RIM_Z = 0.18f;

    // 桌裙（靠近鏡頭那半圈的木頭側面）
    for (int k = 0; k < SEG / 2; ++k) {
        float a0 = PI + k * PI / (SEG / 2), a1 = PI + (k + 1) * PI / (SEG / 2);
        float l0 = 0.55f + 0.45f * -std::sin(a0), l1 = 0.55f + 0.45f * -std::sin(a1);
        ALLEGRO_COLOR t0 = al_map_rgb_f(0.42f * l0, 0.22f * l0, 0.12f * l0), t1 = al_map_rgb_f(0.42f * l1, 0.22f * l1, 0.12f * l1);
        ALLEGRO_COLOR b = rgb(18, 9, 6);
        quad(ep(a0, RIM, RIM_Z), ep(a1, RIM, RIM_Z), ep(a1, RIM, -1.6f), ep(a0, RIM, -1.6f), t0, t1, b, b);
    }
    // 絨布：中央亮、邊緣暗
    const int R = 10;
    auto felt = [](float s) {
        float l = 1 - std::pow(s, 1.7f) * 0.8f;
        return al_map_rgb_f(0.05f + 0.12f * l, 0.20f + 0.32f * l, 0.24f + 0.25f * l);
    };
    for (int r = 0; r < R; ++r) {
        float s0 = r / (float)R, s1 = (r + 1) / (float)R;
        ALLEGRO_COLOR c0 = felt(s0), c1 = felt(s1);
        for (int k = 0; k < SEG; ++k) {
            float a0 = k * 2 * PI / SEG, a1 = (k + 1) * 2 * PI / SEG;
            quad(ep(a0, s0, 0), ep(a1, s0, 0), ep(a1, s1, 0), ep(a0, s1, 0), c0, c0, c1, c1);
        }
    }
    // 遠端桌緣內側
    for (int k = 0; k < SEG / 2; ++k) {
        float a0 = k * PI / (SEG / 2), a1 = (k + 1) * PI / (SEG / 2);
        quad(ep(a0, 1, 0), ep(a1, 1, 0), ep(a1, 1, RIM_Z), ep(a0, 1, RIM_Z), rgb(30, 16, 10), rgb(30, 16, 10), rgb(70, 38, 22), rgb(70, 38, 22));
    }
    // 桌緣頂面
    for (int k = 0; k < SEG; ++k) {
        float a0 = k * 2 * PI / SEG, a1 = (k + 1) * 2 * PI / SEG;
        float l0 = 0.75f + 0.25f * -std::sin(a0), l1 = 0.75f + 0.25f * -std::sin(a1);
        ALLEGRO_COLOR i0 = al_map_rgb_f(0.72f * l0, 0.45f * l0, 0.25f * l0), i1 = al_map_rgb_f(0.72f * l1, 0.45f * l1, 0.25f * l1);
        ALLEGRO_COLOR o0 = al_map_rgb_f(0.45f * l0, 0.24f * l0, 0.13f * l0), o1 = al_map_rgb_f(0.45f * l1, 0.24f * l1, 0.13f * l1);
        quad(ep(a0, 1, RIM_Z), ep(a1, 1, RIM_Z), ep(a1, RIM, RIM_Z), ep(a0, RIM, RIM_Z), i0, i1, o1, o0);
    }
    al_draw_prim(vs.data(), nullptr, nullptr, 0, (int)vs.size(), ALLEGRO_PRIM_TRIANGLE_LIST);

    // 桌緣高光 + 絨布上的金色虛線裝飾
    float px = 0, py = 0;
    for (int k = 0; k <= SEG; ++k) {
        float a = k * 2 * PI / SEG, x = 0, y = 0;
        cam.project(ep(a, 1.003f, RIM_Z), x, y);
        if (k > 0) al_draw_line(px, py, x, y, rgba(255, 200, 130, 0.55f), 1.5f);
        px = x; py = y;
    }
    for (int k = 0; k < SEG; k += 2) {
        float a0 = k * 2 * PI / SEG, a1 = (k + 1) * 2 * PI / SEG, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        cam.project(ep(a0, 0.93f, 0.002f), x0, y0);
        cam.project(ep(a1, 0.93f, 0.002f), x1, y1);
        al_draw_line(x0, y0, x1, y1, rgba(244, 204, 96, 0.28f), 2);
    }

    // 吊燈打在桌上的光
    drawWorldQuad(art.dot(), Vec3(0, 1.2f, 0.003f), 10.5f, 6.5f, al_map_rgba_f(0.10f, 0.09f, 0.05f, 0), true);

    // 已被收走的中央牌位置：淡淡的框
    if (withSlots) {
        for (int i = 0; i < (int)game.tableCards.size(); ++i) {
            if (!game.tableCards[i].isRemoved) continue;
            CardEnt e;
            e.pos = tableSlot(i); e.flip = 0; e.pitch = 0; e.lift = 0; e.scale = TABLE_SCALE;
            float sx[4], sy[4];
            if (!projectCard(e, sx, sy)) continue;
            for (int j = 0; j < 4; ++j)
                al_draw_line(sx[j], sy[j], sx[(j + 1) % 4], sy[(j + 1) % 4], rgba(244, 204, 96, 0.22f), 1.5f);
        }
    }
}

void TrioScene::drawCardShadow(const CardEnt& e) {
    Vec3 U, V, N;
    cardFrame(e, U, V, N);
    Vec3 C = cardCenter(e);
    float hw = 0.5f * CARD_W * e.scale * 1.32f, hh = 0.5f * CARD_LEN * e.scale * 1.32f;
    const float S[4] = {-1, 1, 1, -1}, T[4] = {1, 1, -1, -1}, UU[4] = {0, 128, 128, 0}, VV[4] = {0, 0, 176, 176};
    float a = 0.5f / (1 + C.z * C.z * 2.5f);
    ALLEGRO_VERTEX v[4];
    for (int i = 0; i < 4; ++i) {
        Vec3 P = C + U * (S[i] * hw) + V * (T[i] * hh);
        Vec3 Sp(P.x + P.z * 0.3f + 0.06f, P.y - P.z * 0.34f - 0.08f, 0.004f);
        if (!cam.project(Sp, v[i].x, v[i].y)) return;
        v[i].z = 0; v[i].u = UU[i]; v[i].v = VV[i]; v[i].color = al_map_rgba_f(0, 0, 0, a);
    }
    ALLEGRO_VERTEX tri[6] = {v[0], v[1], v[2], v[0], v[2], v[3]};
    al_draw_prim(tri, nullptr, art.glow(), 0, 6, ALLEGRO_PRIM_TRIANGLE_LIST);
}

void TrioScene::drawCardGlow(const CardEnt& e, ALLEGRO_COLOR c, float grow) {
    float sx[4], sy[4];
    if (!projectCard(e, sx, sy, 1.45f * grow)) return;
    const float UU[4] = {0, 128, 128, 0}, VV[4] = {0, 0, 176, 176};
    ALLEGRO_VERTEX v[4];
    for (int i = 0; i < 4; ++i) { v[i].x = sx[i]; v[i].y = sy[i]; v[i].z = 0; v[i].u = UU[i]; v[i].v = VV[i]; v[i].color = c; }
    ALLEGRO_VERTEX tri[6] = {v[0], v[1], v[2], v[0], v[2], v[3]};
    additive();
    al_draw_prim(tri, nullptr, art.glow(), 0, 6, ALLEGRO_PRIM_TRIANGLE_LIST);
    normal();
}

void TrioScene::drawCardMesh(const CardEnt& e, float alpha) {
    Vec3 U, V, N;
    cardFrame(e, U, V, N);
    Vec3 C = cardCenter(e);
    float hw = 0.5f * CARD_W * e.scale, hh = 0.5f * CARD_LEN * e.scale;
    bool front = dot(N, cam.eye - C) > 0;
    ALLEGRO_BITMAP* tex = front ? art.face(e.value) : art.back();
    Vec3 Nv = front ? N : N * -1.f;
    float l = 0.88f + 0.12f * std::fmax(0.f, dot(Nv, LIGHT));
    ALLEGRO_COLOR col = al_map_rgba_f(l * alpha, l * alpha, l * alpha, alpha);

    // 切成 4x4 小格：透視下貼圖不會歪斜
    const int G = 4;
    float px[G + 1][G + 1], py[G + 1][G + 1];
    for (int j = 0; j <= G; ++j)
        for (int i = 0; i <= G; ++i) {
            float s = -1 + 2.f * i / G, t = 1 - 2.f * j / G;
            if (!cam.project(C + U * (s * hw) + V * (t * hh), px[j][i], py[j][i])) return;
        }
    ALLEGRO_VERTEX vt[G * G * 6];
    int n = 0;
    auto vert = [&](int i, int j) {
        ALLEGRO_VERTEX& v = vt[n++];
        v.x = px[j][i]; v.y = py[j][i]; v.z = 0;
        float u = (float)i / G * CardArt::TW;
        v.u = front ? u : CardArt::TW - u;
        v.v = (float)j / G * CardArt::TH;
        v.color = col;
    };
    for (int j = 0; j < G; ++j)
        for (int i = 0; i < G; ++i) {
            vert(i, j); vert(i + 1, j); vert(i + 1, j + 1);
            vert(i, j); vert(i + 1, j + 1); vert(i, j + 1);
        }
    al_draw_prim(vt, nullptr, tex, 0, n, ALLEGRO_PRIM_TRIANGLE_LIST);
}

void TrioScene::drawCardsAndEffects() {
    std::vector<CardEnt> ents = buildEntities();
    for (auto& e : ents) {
        auto it = anims.find(e.key);
        if (it != anims.end()) {
            e.pos.y = it->second.pos.y; e.pos.z = it->second.pos.z;
            if (!(e.inTurn && shakeTimer > 0)) e.pos.x = it->second.pos.x;
            e.flip = it->second.flip; e.pitch = it->second.pitch; e.lift = it->second.lift;
        }
        e.depth = cam.depthOf(cardCenter(e));
    }
    std::stable_sort(ents.begin(), ents.end(), [](const CardEnt& a, const CardEnt& b) { return a.depth > b.depth; });

    for (const auto& e : ents) drawCardShadow(e);

    float pulse = 0.5f + 0.5f * std::sin((float)clock * 4.5f);
    const CardEnt* hovered = nullptr;
    const CardEnt* aimed = nullptr;
    for (const auto& e : ents) {
        bool hov = hoverValid && sameKey(hoverKey, e.key);
        if (hov) hovered = &e;
        if (e.aimed) aimed = &e;
        if (e.inTurn && game.resolving) {
            drawCardGlow(e, game.pendingSuccess ? withAlpha(rgb(120, 255, 150), 0.9f) : withAlpha(rgb(255, 70, 70), 0.85f), 1.05f);
        } else if (e.aimed) {
            drawCardGlow(e, withAlpha(avatarColor(game.currentPlayerIndex), 0.7f + 0.3f * pulse), 1.1f);
        } else if (hov) {
            drawCardGlow(e, withAlpha(rgb(255, 240, 160), 1.f), 1.1f);
        } else if (e.clickable) {
            drawCardGlow(e, withAlpha(rgb(255, 196, 70), 0.3f + 0.3f * pulse), 1.f);
        } else if (e.inTurn) {
            drawCardGlow(e, withAlpha(rgb(190, 225, 255), 0.55f), 1.f);
        }
        drawCardMesh(e);
    }

    // 收牌飛行動畫
    for (const auto& f : flyers) {
        float p = (float)((clock - f.start - f.delay) / FLY_TIME);
        if (p >= 1) continue;
        CardEnt e;
        e.key = {-1, -1, -1};
        e.value = f.value;
        float q = easeOut(std::fmax(0.f, p));
        e.pos = lerp(f.from, f.to, q) + Vec3(0, 0, std::sin(q * PI) * 2.2f);
        e.flip = 0; e.pitch = 0.4f * q; e.lift = 0;
        e.scale = f.scale + (0.5f - f.scale) * q;
        drawCardGlow(e, withAlpha(rgb(255, 220, 120), 0.6f), 1.f);
        drawCardMesh(e);
    }

    labelHover = hovered != nullptr;
    if (hovered) labelHoverEnt = *hovered;
    labelAim = aimed != nullptr;
    if (aimed) labelAimEnt = *aimed;
}

// 卡牌上方的提示（畫在名牌之後，才不會被蓋住）
void TrioScene::drawCardLabels() {
    const CardEnt* hovered = labelHover ? &labelHoverEnt : nullptr;
    const CardEnt* aimed = labelAim ? &labelAimEnt : nullptr;
    // 滑鼠停留標籤
    if (hovered) {
        float x, y;
        if (cardTopScreen(*hovered, x, y)) {
            std::string tag;
            bool own = hovered->key.type == 1 && hovered->key.playerIdx == humanIndex();
            if (hovered->key.type == 0) tag = "翻開這張";
            else if (hovered->isMin && hovered->isMax) tag = own ? "翻開我的最後一張" : "最後一張";
            else if (hovered->isMin) tag = own ? "翻開我的最小牌" : "最小 MIN";
            else tag = own ? "翻開我的最大牌" : "最大 MAX";
            float tw = (float)al_get_text_width(fontMid, tag.c_str()) + 26;
            Rect r = {x - tw / 2, y - 40, tw, 32};
            al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 16, 16, rgba(30, 14, 50, 0.92f));
            al_draw_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 16, 16, rgb(255, 228, 140), 2);
            al_draw_filled_triangle(x - 7, r.y + r.h, x + 7, r.y + r.h, x, r.y + r.h + 8, rgb(255, 228, 140));
            textCentered(fontMid, rgb(255, 240, 200), r, tag);
        }
    }
    // AI 正要翻的牌：彈跳箭頭
    if (aimed) {
        float x, y;
        if (cardTopScreen(*aimed, x, y)) {
            float b = 6 * std::fabs(std::sin((float)clock * 6));
            ALLEGRO_COLOR c = avatarColor(game.currentPlayerIndex);
            float ty = y - 14 - b;
            al_draw_filled_triangle(x - 15, ty - 18, x + 15, ty - 18, x, ty + 2, rgba(0, 0, 0, 0.5f));
            al_draw_filled_triangle(x - 13, ty - 20, x + 13, ty - 20, x, ty - 1, c);
        }
    }
}

// ----- 名牌 / HUD -----
void TrioScene::drawNameplate(int pIdx, float x, float y, bool center) {
    const Player& pl = game.players[pIdx];
    bool isHuman = pIdx == humanIndex();
    bool cur = (phase == TrioPhase::Playing || phase == TrioPhase::Ending) && pIdx == game.currentPlayerIndex;
    std::string name = isHuman ? "你" : pl.name;
    int trios = (int)pl.collected.size();
    if (hideTrioPlayer == pIdx && !flyers.empty() && trios > 0) trios--;

    float tw = (float)al_get_text_width(fontMid, name.c_str());
    const float mw = 17, step = 6, gw = mw + 2 * step;
    float triosW = trios > 0 ? 10 + trios * gw + (trios - 1) * 6 : 0;
    float w = 50 + tw + 14 + triosW, h = 38;
    float x0 = center ? x - w / 2 : x;
    ALLEGRO_COLOR ac = avatarColor(pIdx);

    al_draw_filled_rounded_rectangle(x0 + 2, y + 4, x0 + w + 2, y + h + 4, 19, 19, rgba(0, 0, 0, 0.45f));
    al_draw_filled_rounded_rectangle(x0, y, x0 + w, y + h, 19, 19, rgba(24, 12, 40, 0.88f));
    if (cur) {
        float p = 0.6f + 0.4f * std::sin((float)clock * 5);
        al_draw_rounded_rectangle(x0 - 2, y - 2, x0 + w + 2, y + h + 2, 21, 21, withAlpha(ac, p), 3.5f);
    } else {
        al_draw_rounded_rectangle(x0, y, x0 + w, y + h, 19, 19, rgba(255, 255, 255, 0.18f), 1.5f);
    }
    al_draw_filled_circle(x0 + 20, y + h / 2, 14, ac);
    al_draw_circle(x0 + 20, y + h / 2, 14, rgba(255, 255, 255, 0.7f), 1.5f);
    std::string ini = isHuman ? "你" : (pl.name.empty() ? "?" : pl.name.substr(pl.name.size() - 1));
    textCentered(fontSmall, rgb(30, 16, 40), {x0 + 6, y + 5, 28, 28}, ini);
    text(fontMid, cur ? rgb(255, 236, 170) : rgb(240, 236, 250), x0 + 42, y + h / 2 - al_get_font_line_height(fontMid) / 2.f, 0, name);

    float tx = x0 + 50 + tw + 10;
    for (int t = 0; t < trios; ++t) {
        int v = pl.collected[t].value;
        for (int k = 0; k < 3; ++k) drawMiniCard(tx + k * step, y + 3 + (k == 1 ? -1.f : 0.f), mw, v);
        tx += gw + 6;
    }
}

void TrioScene::drawNameplates() {
    for (int p : aiIndices()) {
        Vec3 a = seatAnchor(p);
        float x, y;
        if (cam.project(Vec3(a.x, a.y + aiCardScale() * CARD_LEN * 0.5f + 0.25f, 0), x, y)) drawNameplate(p, x, y - 44, true);
    }
    drawNameplate(humanIndex(), 18, H - 56.f, false);
}

void TrioScene::drawTray() {
    Rect r = {16, 300, 236, 200};
    drawPanel(r, 0.85f);
    text(fontTiny, rgba(255, 230, 180, 0.7f), r.x + 16, r.y + 8, 0, "本回合");

    const auto& f = game.currentTurnFlipped;
    for (int k = 0; k < 3; ++k) {
        float x = r.x + 16 + k * 70, y = r.y + 32, w = 50, h = w * 1.4f;
        if (k < (int)f.size()) {
            drawMiniCard(x, y, w, f[k].value);
        } else {
            al_draw_rounded_rectangle(x, y, x + w, y + h, 5, 5, rgba(255, 255, 255, 0.22f), 1.5f);
            textCentered(fontMid, rgba(255, 255, 255, 0.22f), {x, y, w, h}, "?");
        }
    }

    std::string head, sub;
    ALLEGRO_COLOR hc = rgb(255, 236, 170);
    const Player& cur = game.players[game.currentPlayerIndex];
    bool human = !cur.isAI;
    std::string who = human ? "你" : cur.name;
    if (phase == TrioPhase::Playing && game.resolving) {
        if (lastResolveSuccess) {
            head = "成功湊齊 Trio！";
            sub = who + " 收下三張 " + std::to_string(lastResolveValue) + "！點擊畫面可繼續";
            hc = rgb(140, 255, 160);
        } else {
            head = "數字不同，配對失敗";
            sub = "牌會蓋回原位，記住它們！點擊畫面可繼續";
            hc = rgb(255, 120, 110);
        }
    } else if (human) {
        if (game.turnState == 0) { head = "輪到你了"; sub = "點擊發光的牌：中央任一張，或任一玩家手牌的最小 / 最大"; }
        else if (game.turnState == 1) { head = "目標數字 [" + std::to_string(f[0].value) + "]"; sub = "再翻出一張 " + std::to_string(f[0].value) + "，就能繼續翻第三張"; }
        else { head = "差一張就成功！"; sub = "再翻一張 " + std::to_string(f[0].value) + " 就能湊成 Trio"; }
    } else {
        if (game.turnState == 0) head = who + (aiHasTarget ? " 選好了…" : " 思考中…");
        else head = who + " 想找 [" + std::to_string(f[0].value) + "]";
        sub = aiHasTarget ? "箭頭指著的就是它要翻的牌" : "注意看它翻了哪些牌";
        hc = avatarColor(game.currentPlayerIndex);
    }
    float tx = r.x + 16;
    text(fontMid, hc, tx, r.y + 110, 0, head);
    auto lines = wrap(fontTiny, sub, r.w - 32);
    for (int i = 0; i < (int)lines.size() && i < 3; ++i)
        text(fontTiny, rgba(235, 228, 245, 0.85f), tx, r.y + 142 + i * 18.f, 0, lines[i]);
}

void TrioScene::drawHUD() {
    // 左上：回合
    {
        Rect r = {16, 10, 180, 50};   // 靠最上緣，才不會蓋到牆上的彩旗
        drawPanel(r, 0.85f);
        text(fontTiny, rgba(255, 230, 180, 0.7f), r.x + 16, r.y + 6, 0, "ROUND");
        text(fontMid, rgb(255, 236, 170), r.x + 16, r.y + 22, 0, "第 " + std::to_string(game.turnCount + 1) + " 回合");
    }
    drawTray();
    const char* labels[4] = {"連鎖表", "存檔", sfx.isMuted() ? "音效關" : "音效開", "選單"};
    for (int i = 0; i < 4; ++i) drawButton(topButton(i), labels[i], i == 2 && sfx.isMuted(), true);
}

void TrioScene::drawTurnIntro() {
    if (introTimer <= 0 || phase != TrioPhase::Playing || game.resolving) return;
    double total = pace(INTRO_TIME);
    float p = 1 - (float)(introTimer / total);
    float a = clampf(p * 6, 0, 1) * clampf((1 - p) * 4, 0, 1);
    bool human = !game.players[game.currentPlayerIndex].isAI;
    ALLEGRO_COLOR c = avatarColor(game.currentPlayerIndex);
    float cy = 352, hh = human ? 46.f : 34.f;
    float slide = (1 - easeOut(p * 2.5f)) * 220;
    std::vector<ALLEGRO_VERTEX> vs;
    auto pv = [&](float x, float y, ALLEGRO_COLOR col) { ALLEGRO_VERTEX v; v.x = x; v.y = y; v.z = 0; v.u = v.v = 0; v.color = col; vs.push_back(v); };
    ALLEGRO_COLOR mid = withAlpha(mix(c, rgb(20, 10, 30), 0.55f), 0.88f * a), edge = al_map_rgba_f(0, 0, 0, 0);
    pv(0, cy - hh, edge); pv(640, cy - hh, mid); pv(640, cy + hh, mid);
    pv(0, cy - hh, edge); pv(640, cy + hh, mid); pv(0, cy + hh, edge);
    pv(640, cy - hh, mid); pv(W, cy - hh, edge); pv(W, cy + hh, edge);
    pv(640, cy - hh, mid); pv(W, cy + hh, edge); pv(640, cy + hh, mid);
    al_draw_prim(vs.data(), nullptr, nullptr, 0, (int)vs.size(), ALLEGRO_PRIM_TRIANGLE_LIST);
    al_draw_line(200, cy - hh, 1080, cy - hh, withAlpha(c, a), 2);
    al_draw_line(200, cy + hh, 1080, cy + hh, withAlpha(c, a), 2);
    std::string s = human ? "輪到你了！" : game.players[game.currentPlayerIndex].name + " 的回合";
    ALLEGRO_FONT* f = human ? fontTitle : fontBig;
    textOutlined(f, withAlpha(rgb(255, 248, 230), a), withAlpha(rgb(30, 10, 40), a), 640 - slide, cy - al_get_font_line_height(f) / 2.f,
                     ALLEGRO_ALIGN_CENTRE, s, 3);
}

// ----- 粒子 -----
void TrioScene::drawParticles() {
    for (auto& o : fx) o->draw();   // Particle 自己知道怎麼畫彩紙和星光
}

// ----- 各場景 -----
void TrioScene::draw() {
    switch (phase) {
    case TrioPhase::Menu: drawMenu(); break;
    case TrioPhase::Setup: drawSetup(); break;
    case TrioPhase::About: drawAbout(); break;
    case TrioPhase::Dealing: drawDealing(); break;
    case TrioPhase::Playing: drawPlaying(); break;
    case TrioPhase::Ending: drawPlaying(); drawEnding(); break;
    }
    drawParticles();
    if (toastTime > 0) {
        float a = clampf((float)toastTime / 0.4f, 0, 1);
        float tw = (float)al_get_text_width(fontMid, toast.c_str()) + 44;
        Rect r = {640 - tw / 2, 190, tw, 46};
        al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 23, 23, rgba(20, 10, 30, 0.9f * a));
        al_draw_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 23, 23, rgba(244, 204, 96, a), 2);
        textCentered(fontMid, rgba(255, 240, 190, a), r, toast);
    }
}

void TrioScene::drawMenu() {
    drawBackdrop();
    drawTable(false);
    // 左右兩組牌立在桌上，偶爾翻轉一圈
    std::vector<CardEnt> cards;
    const int vals[6] = {7, 7, 7, 1, 6, 8};
    for (int i = 0; i < 6; ++i) {
        int side = i < 3 ? -1 : 1, k = i % 3;
        CardEnt e;
        e.key = {-1, -1, i};
        e.value = vals[i];
        e.pos = Vec3(side * (6.4f - k * 1.05f), -1.2f + k * 0.05f, 1.45f + 0.12f * std::sin((float)clock * 2 + i));
        float ph = (float)std::fmod(clock * 0.22 + i * 0.13, 1.0);
        e.flip = ph < 0.18f ? 2 * PI * smooth(ph / 0.18f) : 0;
        e.pitch = 1.0f;
        e.lift = 0;
        e.scale = 1.75f;
        e.depth = cam.depthOf(e.pos);
        cards.push_back(e);
    }
    std::stable_sort(cards.begin(), cards.end(), [](const CardEnt& a, const CardEnt& b) { return a.depth > b.depth; });
    for (auto& e : cards) drawCardShadow(e);
    for (auto& e : cards) { drawCardGlow(e, withAlpha(rgb(255, 200, 80), 0.5f), 1.1f); drawCardMesh(e); }

    const char* letters[4] = {"T", "R", "I", "O"};
    const int lc[4] = {1, 3, 6, 11};
    float lx = 640 - 150;
    for (int i = 0; i < 4; ++i) {
        float bob = 5 * std::sin((float)clock * 2.2f + i * 0.9f);
        float w = (float)al_get_text_width(fontHuge, letters[i]);
        textOutlined(fontHuge, CardArt::color(lc[i]), rgb(30, 10, 40), lx + w / 2, 62 + bob, ALLEGRO_ALIGN_CENTRE, letters[i], 5);
        lx += w + 14;
    }
    textOutlined(fontBig, rgb(255, 244, 220), rgb(30, 10, 40), 640, 176, ALLEGRO_ALIGN_CENTRE, "回憶三重奏 · 策略記憶卡牌", 3);

    al_draw_filled_rounded_rectangle(640 - 190, 352, 640 + 190, 652, 22, 22, rgba(18, 8, 30, 0.6f));
    const char* labels[] = {"開始遊戲", "讀取存檔", "遊戲規則", "回到合集"};
    for (int i = 0; i < 4; ++i) drawButton(menuButton(i), labels[i]);
    text(fontTiny, rgba(255, 255, 255, 0.45f), 640, H - 26.f, ALLEGRO_ALIGN_CENTRE, "C++ / Allegro 5　·　M 鍵靜音　·　F12 截圖");
}

void TrioScene::drawSetup() {
    drawBackdrop();
    drawTable(false);
    al_draw_filled_rectangle(0, 0, W, H, rgba(0, 0, 0, 0.35f));
    drawPanel({640 - 340.f, 80, 680, 610}, 0.92f);
    textOutlined(fontBig, rgb(255, 228, 140), rgb(30, 10, 40), 640, 96, ALLEGRO_ALIGN_CENTRE, "遊戲設定", 2);

    text(fontMid, rgb(240, 232, 250), 640, 172, ALLEGRO_ALIGN_CENTRE, "電腦玩家人數");
    for (int i = 0; i < 4; ++i) drawButton(setupAIButton(i), std::to_string(i + 2) + " 位", setupAIs == i + 2);
    int total = setupAIs + 1;
    int h = total == 3 ? 9 : total == 4 ? 7 : total == 5 ? 6 : 5;
    int t = total == 3 ? 9 : total == 4 ? 8 : 6;
    text(fontTiny, rgba(230, 220, 245, 0.8f), 640, 266, ALLEGRO_ALIGN_CENTRE,
             "總共 " + std::to_string(total) + " 人　·　每人手牌 " + std::to_string(h) + " 張　·　中央 " + std::to_string(t) + " 張");

    text(fontMid, rgb(240, 232, 250), 640, 304, ALLEGRO_ALIGN_CENTRE, "電腦難度");
    drawButton(setupDiffButton(0), "普通（會遺忘）", setupDiff == 1);
    drawButton(setupDiffButton(1), "困難（過目不忘）", setupDiff == 2);
    text(fontTiny, rgba(230, 220, 245, 0.8f), 640, 398, ALLEGRO_ALIGN_CENTRE,
             setupDiff == 1 ? "每張翻開過的牌，電腦只有 65% 機率記住" : "電腦記住所有翻開過的牌，並會阻斷你的連鎖");

    text(fontMid, rgb(240, 232, 250), 640, 436, ALLEGRO_ALIGN_CENTRE, "遊戲節奏");
    const char* sp[3] = {"慢速", "標準", "快速"};
    for (int i = 0; i < 3; ++i) drawButton(setupSpeedButton(i), sp[i], setupSpeed == i);
    text(fontTiny, rgba(230, 220, 245, 0.8f), 640, 528, ALLEGRO_ALIGN_CENTRE, "控制電腦翻牌與結果停留的時間");

    drawButton(setupStart(), "開始遊戲");
    drawButton(setupBack(), "返回主選單");
}

void TrioScene::drawAbout() {
    drawBackdrop();
    drawTable(false);
    al_draw_filled_rectangle(0, 0, W, H, rgba(0, 0, 0, 0.35f));
    Rect box = {120, 70, 1040, 570};
    drawPanel(box, 0.92f);
    textOutlined(fontBig, rgb(255, 228, 140), rgb(30, 10, 40), 640, 84, ALLEGRO_ALIGN_CENTRE, "遊戲規則", 2);

    const char* rules[] = {
        "數字 1～12 的卡牌各 3 張。依人數發手牌（由小到大排好），其餘蓋在桌面中央。",
        "每次可以翻：中央任一張牌，或任一位玩家（包含自己）手牌中「最小」或「最大」的那張。",
        "前兩張數字不同 → 回合結束；相同 → 可以翻第三張；三張相同 → 收下這組 Trio！",
        "沒湊成的牌會蓋回原位，請記住它們的位置。",
        "勝利：收集到數字 7 的 Trio，或兩組「連鎖」的 Trio（兩數相加或相差 7）。",
        "操作：會發光的牌就是可以點的牌，直接點擊即可翻開。",
    };
    float y = box.y + 70;
    for (const char* r : rules) {
        auto lines = wrap(fontSmall, std::string("•  ") + r, box.w - 70);
        for (auto& l : lines) { text(fontSmall, rgb(240, 236, 250), box.x + 34, y, 0, l); y += 28; }
        y += 6;
    }
    text(fontMid, rgb(255, 228, 140), box.x + 34, y + 8, 0, "卡牌下方左右角 = 可以和它連鎖的數字");
    y += 46;
    for (int v = 1; v <= 12; ++v) drawMiniCard(box.x + 34 + (v - 1) * 82.f, y, 70, v);
    // 放大範例：5 號牌
    float ey = y + 118;
    drawMiniCard(box.x + 34, ey, 92, 5);
    float ex = box.x + 150;
    text(fontMid, rgb(255, 236, 170), ex, ey + 4, 0, "例：5 號牌");
    text(fontSmall, rgb(240, 236, 250), ex, ey + 38, 0, "左下角 2 → 5 + 2 = 7　　右下角 12 → 12 − 5 = 7");
    text(fontSmall, rgb(240, 236, 250), ex, ey + 66, 0, "所以 Trio [5] 搭配 Trio [2] 或 Trio [12]，就能連鎖獲勝！");
    text(fontSmall, rgba(255, 210, 120, 0.9f), ex, ey + 94, 0, "7 號牌的角落是星星：一組 Trio [7] 直接獲勝。");
    drawButton({640 - 120.f, 652, 240, 50}, "返回");
}

void TrioScene::drawDealing() {
    drawBackdrop();
    drawTable(false);

    struct Item { MemoryKey key; int value; Vec3 pos; float flip, pitch, scale; };
    std::vector<Item> items;
    size_t maxHand = 0;
    for (auto& p : game.players) maxHand = std::max(maxHand, p.hand.size());
    for (size_t r = 0; r < maxHand; ++r)
        for (int p = 0; p < (int)game.players.size(); ++p)
            if (r < game.players[p].hand.size()) items.push_back({{1, p, (int)r}, game.players[p].hand[r].value, Vec3(), 0, 0, 0});
    for (int i = 0; i < (int)game.tableCards.size(); ++i) items.push_back({{0, 0, i}, game.tableCards[i].value, Vec3(), 0, 0, 0});

    std::vector<CardEnt> ents;
    Vec3 deck(0, 0.45f, 0.02f);
    int inDeck = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        Item& it = items[i];
        cardTarget(it.key, false, it.pos, it.flip, it.pitch, it.scale);
        double t = (sceneTime - i * DEAL_STEP) / DEAL_FLIGHT;
        if (t < 0) { inDeck++; continue; }
        float p = easeOut((float)t);
        bool own = it.key.type == 1 && it.key.playerIdx == humanIndex();
        CardEnt e;
        e.key = it.key;
        e.value = it.value;
        e.pos = lerp(deck, it.pos, p) + Vec3(0, 0, std::sin(p * PI) * 1.4f);
        e.flip = own ? PI * (1 - smooth((p - 0.5f) / 0.5f)) : PI;
        e.pitch = it.pitch * p;
        e.lift = 0;
        e.scale = TABLE_SCALE + (it.scale - TABLE_SCALE) * p;
        if (own && p < 1) e.flip = std::fmax(e.flip, 0.001f);
        e.depth = cam.depthOf(e.pos);
        ents.push_back(e);
    }
    for (int k = 0; k < std::min(inDeck, 12); ++k) {
        CardEnt e;
        e.key = {-1, -1, k};
        e.value = 1;
        e.pos = deck + Vec3(0, 0, k * 0.03f);
        e.flip = PI; e.pitch = 0; e.lift = 0; e.scale = TABLE_SCALE;
        e.depth = cam.depthOf(e.pos);
        ents.push_back(e);
    }
    std::stable_sort(ents.begin(), ents.end(), [](const CardEnt& a, const CardEnt& b) { return a.depth > b.depth; });
    for (auto& e : ents) drawCardShadow(e);
    for (auto& e : ents) drawCardMesh(e);

    textOutlined(fontMid, rgb(255, 236, 170), rgb(30, 10, 40), 640, 120, ALLEGRO_ALIGN_CENTRE, "發牌中…（點擊畫面可跳過）", 2);
}

void TrioScene::drawPlaying() {
    drawBackdrop();
    drawTable(true);
    // 目前玩家座位的聚光燈
    if (!game.players.empty()) {
        int cp = game.currentPlayerIndex;
        Vec3 s = cp == humanIndex() ? Vec3(0, HUMAN_Y + 0.6f, 0.005f) : seatAnchor(cp) + Vec3(0, 0, 0.005f);
        float p = 0.8f + 0.2f * std::sin((float)clock * 3);
        ALLEGRO_COLOR c = avatarColor(cp);
        drawWorldQuad(art.dot(), s, 4.6f, 2.4f, al_map_rgba_f(c.r * 0.32f * p, c.g * 0.32f * p, c.b * 0.32f * p, 0), true);
    }
    drawCardsAndEffects();
    drawNameplates();
    drawCardLabels();
    drawHUD();

    // 成功：大字 TRIO!
    if (phase == TrioPhase::Playing && game.resolving && lastResolveSuccess) {
        float p = (float)resolveElapsed;
        float s = easeOutBack(p / 0.45f);
        float a = clampf((2.2f - p) / 0.4f, 0, 1);
        if (s > 0.01f && a > 0) {
            ALLEGRO_TRANSFORM t, id;
            al_identity_transform(&t);
            al_scale_transform(&t, s, s);
            al_rotate_transform(&t, -0.06f);
            al_translate_transform(&t, 640, 262);
            al_use_transform(&t);
            ALLEGRO_COLOR fc = CardArt::color(lastResolveValue);
            textOutlined(fontHuge, withAlpha(rgb(255, 250, 235), a), withAlpha(CardArt::darker(lastResolveValue, 0.55f), a), 0, -58,
                             ALLEGRO_ALIGN_CENTRE, "TRIO!", 7);
            al_draw_text(fontHuge, withAlpha(fc, a * 0.35f), 0, -58, ALLEGRO_ALIGN_CENTRE, "TRIO!");
            al_identity_transform(&id);
            al_use_transform(&id);
        }
    }
    drawTurnIntro();
    if (showChain) drawChainOverlay();
}

void TrioScene::drawChainOverlay() {
    al_draw_filled_rectangle(0, 0, W, H, rgba(0, 0, 0, 0.6f));
    Rect r = {640 - 320.f, 130, 640, 460};
    drawPanel(r, 0.96f);
    textOutlined(fontBig, rgb(255, 228, 140), rgb(30, 10, 40), r.cx(), r.y + 18, ALLEGRO_ALIGN_CENTRE, "連鎖勝利對照表", 2);
    text(fontSmall, rgb(235, 228, 245), r.cx(), r.y + 70, ALLEGRO_ALIGN_CENTRE, "兩組 Trio 的數字「相加或相差為 7」即獲勝（牌的下方角落也有標示）");
    int pairs[8][2] = {{1, 6}, {1, 8}, {2, 5}, {2, 9}, {3, 4}, {3, 10}, {4, 11}, {5, 12}};
    for (int i = 0; i < 8; ++i) {
        float x = r.x + 46 + (i % 4) * 142, y = r.y + 110 + (i / 4) * 106;
        drawMiniCard(x, y, 52, pairs[i][0]);
        text(fontMid, rgb(255, 236, 170), x + 64, y + 24, ALLEGRO_ALIGN_CENTRE, "+");
        drawMiniCard(x + 76, y, 52, pairs[i][1]);
    }
    drawMiniCard(r.cx() - 150, r.y + 330, 52, 7);
    text(fontMid, rgb(255, 200, 200), r.cx() - 84, r.y + 352, 0, "數字 7 的 Trio → 直接獲勝");
    text(fontTiny, rgba(255, 255, 255, 0.5f), r.cx(), r.y + r.h - 26, ALLEGRO_ALIGN_CENTRE, "點擊任意處關閉");
}

void TrioScene::drawEnding() {
    float a = clampf((float)sceneTime / 0.5f, 0, 1);
    al_draw_filled_rectangle(0, 0, W, H, rgba(0, 0, 0, 0.6f * a));
    float s = easeOutBack((float)sceneTime / 0.5f);
    Rect r = {640 - 380.f, 100, 760, 540};
    ALLEGRO_TRANSFORM t, id;
    al_identity_transform(&t);
    al_translate_transform(&t, -640, -370);
    al_scale_transform(&t, 0.85f + 0.15f * s, 0.85f + 0.15f * s);
    al_translate_transform(&t, 640, 370);
    al_use_transform(&t);

    drawPanel(r, 0.95f * a);
    bool humanWon = winner == humanIndex();
    std::string title = winner < 0 ? "平手！牌已全部收完" : (humanWon ? "你贏了！" : game.players[winner].name + " 獲勝！");
    textOutlined(fontTitle, humanWon ? rgb(255, 220, 90) : rgb(255, 240, 220), rgb(40, 10, 50), r.cx(), r.y + 22,
                     ALLEGRO_ALIGN_CENTRE, title, 4);
    if (winner >= 0) {
        text(fontMid, rgb(235, 228, 245), r.cx(), r.y + 104, ALLEGRO_ALIGN_CENTRE, game.getWinReason(winner));
        const auto& col = game.players[winner].collected;
        float total = col.size() * 64.f;
        for (size_t i = 0; i < col.size(); ++i)
            for (int k = 0; k < 3; ++k) drawMiniCard(r.cx() - total / 2 + i * 64 + k * 8, r.y + 142, 36, col[i].value);
    }
    text(fontSmall, rgb(200, 190, 220), r.cx(), r.y + 212, ALLEGRO_ALIGN_CENTRE, "總回合數：" + std::to_string(game.turnCount));

    float cols[4] = {r.x + 50, r.x + 230, r.x + 480, r.x + 610};
    float y = r.y + 250;
    const char* heads[4] = {"玩家", "收集的 Trio", "翻牌數", "失敗回合"};
    for (int i = 0; i < 4; ++i) text(fontSmall, rgb(255, 214, 110), cols[i], y, 0, heads[i]);
    al_draw_line(r.x + 36, y + 28, r.x + r.w - 36, y + 28, rgba(255, 255, 255, 0.25f), 1);
    y += 38;
    for (int i = 0; i < (int)game.players.size(); ++i) {
        const Player& pl = game.players[i];
        ALLEGRO_COLOR c = (i == winner) ? rgb(255, 230, 130) : rgb(232, 228, 240);
        al_draw_filled_circle(cols[0] - 14, y + 12, 7, avatarColor(i));
        text(fontSmall, c, cols[0], y, 0, i == humanIndex() ? "你" : pl.name);
        if (pl.collected.empty()) text(fontSmall, c, cols[1], y, 0, "—");
        for (size_t k = 0; k < pl.collected.size(); ++k) drawMiniCard(cols[1] + k * 26.f, y - 2, 18, pl.collected[k].value);
        text(fontSmall, c, cols[2], y, 0, std::to_string(pl.flipCount));
        text(fontSmall, c, cols[3], y, 0, std::to_string(pl.failCount));
        y += 32;
    }
    al_identity_transform(&id);
    al_use_transform(&id);
    drawButton(endRestart(), "再來一局");
    drawButton(endMenu(), "返回主選單");
}

std::unique_ptr<Scene> createTrioScene() {
    SoundCenter::get().music(SoundFX::TrioMusic);
    return std::make_unique<TrioScene>();
}
