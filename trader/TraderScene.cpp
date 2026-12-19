#include "TraderScene.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include "../core/Config.h"
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/SoundCenter.h"
#include "TraderArt.h"
#include "TraderRuleBook.h"

using namespace gfx;
using namespace tableart;
namespace tr = traderart;

namespace {
const float PI = 3.14159265f;
const float BANK_R = 26;       // 交易所籌碼的半徑

// 玩家：印章上的字和名字（電腦用編號：對手 1、2、3）
const char* SEAL[MAX_PLAYERS] = {"你", "1", "2", "3"};
const char* SHOP[MAX_PLAYERS] = {"你", "對手 1", "對手 2", "對手 3"};
ALLEGRO_COLOR playerColor(int p) {
    static const int c[MAX_PLAYERS][3] = {{58, 52, 60}, {26, 122, 124}, {176, 70, 96}, {96, 108, 132}};
    return rgb(c[p][0], c[p][1], c[p][2]);
}

// 「棉花 2、茶葉 1」這種字串
std::string goodsList(const std::array<int, TOKEN_KINDS>& n) {
    std::string s;
    for (int k = 0; k < TOKEN_KINDS; ++k)
        if (n[k] > 0) s += (s.empty() ? "" : "、") + std::string(goodName(k)) + " " + std::to_string(n[k]);
    return s.empty() ? "免費" : s;
}
}  // namespace

// ----- 建構 -----
TraderScene::TraderScene()
    : TabletopScene(std::make_unique<TraderRuleBook>(),
                    {"HARBOUR  TRADERS", "期貨商人", std::string("進貨、開店、等大買家上門 · 先到 ") + std::to_string(config::traderWinPoints) + " 分就贏", rgb(34, 82, 66)},
                    {{"對手", {"1 人", "2 人", "3 人"}, {}, &opponents},
                     {"難度",
                      {"簡單", "普通", "困難"},
                      {"電腦常常沒注意到自己買得起", "電腦會挑划算的店來開", "電腦算得很精，也會盯著大買家"},
                      &difficulty}}) {}

std::string TraderScene::playerName(int p) const { return SHOP[p]; }

// ----- 流程 -----
void TraderScene::newGame() {
    auto& dc = DataCenter::get();
    unsigned seed = dc.argSeed ? (unsigned)dc.argSeed : std::random_device{}();
    game = std::make_unique<TraderGame>(opponents + 2, seed);
    aiRng.seed(seed * 7 + 3);
    picked.clear();
    flies.clear();
    for (int k = 0; k < TOKEN_KINDS; ++k) inBank[k] = 0;
    for (int p = 0; p < MAX_PLAYERS; ++p) {
        for (int k = 0; k < TOKEN_KINDS; ++k) inHand[p][k] = 0;
        for (int g = 0; g < GOODS; ++g) inBonus[p][g] = 0;
        inReserved[p] = 0;
        pulse[p] = 0;
    }
    hiddenCards.clear();
    appear.clear();
    for (int t = 0; t < TIERS; ++t)   // 開局：市場的卡一排一排翻開
        for (int s = 0; s < MARKET; ++s) appear.push_back({game->market[t][s].id, -0.15f - (2 - t) * 0.18f - s * 0.06f});
    shownBuyers = game->buyers;
    focus.clear();
    finalAnnounced = false;
    SoundCenter::get().play(SoundFX::Deal);
    queue(1.0f, {});
    queue(0, [this] { startTurn(); });
}

// 自動展示：用困難電腦的想法代替玩家
void TraderScene::autoMove() { doChoice(planTraderAI(*game, 2, aiRng)); }

bool TraderScene::myTurn() const { return phase == Phase::Play && game && !game->over && game->current == 0 && !busy(); }

// 輪到下一位：你就等點擊；電腦就「想一下 → 指出要做什麼 → 做」
void TraderScene::startTurn() {
    if (!game || game->over) return;
    int p = game->current;
    pulse[p] = 1;
    if (p == 0) {
        showBanner("你的回合", 0.8f);
        SoundCenter::get().play(SoundFX::Turn, 0.7f);
        return;
    }
    queue(0.35f, {});
    queue(0.55f, [this, p] {
        aiChoice = planTraderAI(*game, difficulty, aiRng);
        focus.clear();
        switch (aiChoice.kind) {   // 畫面上圈出它要動的東西
        case TraderChoice::TakeDiff:
        case TraderChoice::TakeTwo:
            for (int k : aiChoice.goods) focus.push_back({bankX(k) - BANK_R - 6, bankY() - BANK_R - 38, BANK_R * 2 + 12, BANK_R * 2 + 46});
            break;
        case TraderChoice::Reserve:
            focus.push_back(aiChoice.slot >= 0 ? marketRect(aiChoice.tier, aiChoice.slot) : deckRect(aiChoice.tier));
            break;
        case TraderChoice::Buy:
            focus.push_back(aiChoice.reserved >= 0 ? reservedRect(p, aiChoice.reserved) : marketRect(aiChoice.tier, aiChoice.slot));
            break;
        default: break;
        }
        SoundCenter::get().play(SoundFX::Aim, 0.6f);
    });
    queue(0, [this] {
        focus.clear();
        doChoice(aiChoice);
    });
}

// 一枚籌碼飛過去（落地時呼叫 land）
void TraderScene::flyChip(int kind, float x0, float y0, float r0, float x1, float y1, float r1, float delay, std::function<void()> land) {
    Fly f{Fly::Chip, kind, ShopCard{}, 0, Buyer{}, x0, y0, r0, x1, y1, r1, -delay, std::move(land)};
    flies.push_back(f);
}

// 玩家和電腦都走這裡：TraderChoice → TraderAction → TraderGame::perform()（多型）
void TraderScene::doChoice(const TraderChoice& c) {
    const int p = game->current;
    auto& snd = SoundCenter::get();
    TraderPlayer& pl = game->p[p];
    // ---- 先記下「做之前」的東西：卡從哪裡來、要付什麼 ----
    ShopCard card;
    Rect from{0, 0, 0, 0};
    bool faceUp = true;
    std::array<int, TOKEN_KINDS> pay{};
    int oldId = -1, reservedBefore = (int)pl.reserved.size();
    bool silverLeft = game->bank[SILVER] > 0;
    std::vector<Buyer> buyersBefore = game->buyers;
    if (c.kind == TraderChoice::Buy) {
        card = c.reserved >= 0 ? pl.reserved[c.reserved] : game->market[c.tier][c.slot];
        from = c.reserved >= 0 ? reservedRect(p, c.reserved) : marketRect(c.tier, c.slot);
        game->payment(p, card, pay);
    } else if (c.kind == TraderChoice::Reserve) {
        if (c.slot >= 0) card = game->market[c.tier][c.slot];
        else if (!game->deck[c.tier].empty()) card = game->deck[c.tier].back();
        from = c.slot >= 0 ? marketRect(c.tier, c.slot) : deckRect(c.tier);
        faceUp = c.slot >= 0;
    }
    if (c.slot >= 0 && c.tier >= 0 && c.reserved < 0) oldId = game->market[c.tier][c.slot].id;

    auto action = c.makeAction();
    if (!game->perform(*action)) {
        snd.play(SoundFX::Fail, 0.5f);
        return;
    }
    picked.clear();
    pulse[p] = std::max(pulse[p], 0.6f);
    float wait = 0.55f;
    auto newCardIn = [this, &c, oldId] {   // 市場空出來的位置：翻一張新的，慢慢浮現
        if (c.slot < 0 || c.reserved >= 0) return;
        const ShopCard& n = game->market[c.tier][c.slot];
        if (!n.empty() && n.id != oldId) appear.push_back({n.id, -0.45f});
    };
    auto chipTop = [this](int k) { return bankY() - tr::chipThickness(BANK_R) * std::min(7, std::max(1, game->bank[k])); };

    switch (c.kind) {
    case TraderChoice::TakeDiff:
    case TraderChoice::TakeTwo: {
        std::vector<int> got = c.goods;
        if (c.kind == TraderChoice::TakeTwo) got = {c.goods[0], c.goods[0]};
        for (size_t i = 0; i < got.size(); ++i) {
            int k = got[i];
            float x, y, r;
            handChip(p, k, x, y, r);
            inHand[p][k]++;
            flyChip(k, bankX(k), chipTop(k), BANK_R, x, y - tr::chipThickness(r) * std::max(0, shownTokens(p, k)), r, i * 0.12f,
                    [this, p, k] { inHand[p][k]--; SoundCenter::get().play(SoundFX::Deal, 0.5f, 1.1f + 0.1f * k); });
        }
        snd.play(SoundFX::Click, 0.6f);
        wait = 0.7f;
        break;
    }
    case TraderChoice::Reserve: {
        Rect to = reservedRect(p, reservedBefore);
        inReserved[p]++;
        hiddenCards.push_back(card.id);
        int id = card.id;
        Fly f{faceUp ? Fly::Face : Fly::Back, 0, card, c.tier, Buyer{}, from.x, from.y, from.w, to.x, to.y, to.w, 0,
              [this, p, id] {
                  inReserved[p]--;
                  hiddenCards.erase(std::remove(hiddenCards.begin(), hiddenCards.end(), id), hiddenCards.end());
              }};
        flies.push_back(f);
        newCardIn();
        if (silverLeft) {   // 簽約送 1 個銀元
            float x, y, r;
            handChip(p, SILVER, x, y, r);
            inHand[p][SILVER]++;
            flyChip(SILVER, bankX(SILVER), chipTop(SILVER), BANK_R, x, y - tr::chipThickness(r) * std::max(0, shownTokens(p, SILVER)), r, 0.25f,
                    [this, p] { inHand[p][SILVER]--; SoundCenter::get().play(SoundFX::Aim, 0.6f, 1.4f); });
        }
        snd.play(SoundFX::Flip);
        wait = 0.7f;
        break;
    }
    case TraderChoice::Buy: {
        // 1. 付錢：籌碼從手上飛回交易所
        int i = 0;
        for (int k = 0; k < TOKEN_KINDS; ++k)
            for (int j = 0; j < pay[k]; ++j) {
                float x, y, r;
                handChip(p, k, x, y, r);
                inBank[k]++;
                flyChip(k, x, y, r, bankX(k), bankY() - tr::chipThickness(BANK_R) * std::min(7, shownBank(k)), BANK_R, i * 0.06f,
                        [this, k] { inBank[k]--; });
                ++i;
            }
        if (i > 0) snd.play(SoundFX::Click, 0.5f, 0.9f);
        // 2. 卡飛到買的人面前（照貨物排好）
        int g = card.bonus;
        Rect to = tableauRect(p, g, std::max(0, pl.bonus[g] - 1 - inBonus[p][g]));
        inBonus[p][g]++;
        hiddenCards.push_back(card.id);
        int id = card.id, pts = card.points;
        Fly f{Fly::Face, 0, card, card.tier, Buyer{}, from.x, from.y, from.w, to.x, to.y, to.w, -0.15f - i * 0.03f,
              [this, p, g, id, pts, to] {
                  inBonus[p][g]--;
                  hiddenCards.erase(std::remove(hiddenCards.begin(), hiddenCards.end(), id), hiddenCards.end());
                  SoundCenter::get().play(SoundFX::Match, 0.8f);
                  spawnSparks(fx, to.cx(), to.cy(), 10, tr::goodColor(g));
                  if (pts > 0) {
                      float sx, sy;
                      sealPos(p, sx, sy);
                      fx.push_back(std::make_unique<FloatingText>(sx, sy - 30, "+" + std::to_string(pts), brass(), FontCenter::get()[FontRole::Serif]));
                  }
              }};
        flies.push_back(f);
        newCardIn();
        wait = 0.9f + i * 0.03f;
        // 3. 大買家上門
        if (game->lastBuyer >= 0) {
            int idx = 0;
            for (int k = 0; k < (int)buyersBefore.size(); ++k)
                if (buyersBefore[k].id == game->lastBuyer) idx = k;
            Buyer b = buyersBefore[idx];
            queue(wait, {});
            queue(1.2f, [this, p, idx, b] {
                showBanner("洋行大買家上門  +" + std::to_string(config::traderBuyer), 1.2f);
                SoundCenter::get().play(SoundFX::Trio);
                Rect r = buyerRect(idx);
                float sx, sy;
                sealPos(p, sx, sy);
                shownBuyers = game->buyers;
                Fly f{Fly::BuyerTile, 0, ShopCard{}, 0, b, r.x, r.y, r.w, sx - 22, sy - 22, 44, 0, [this, sx, sy] {
                          fx.push_back(std::make_unique<FloatingText>(sx, sy - 30, "+" + std::to_string(config::traderBuyer), brass(), FontCenter::get()[FontRole::Serif]));
                          spawnConfetti(fx, sx, sy, 24, 0.6f);
                      }};
                flies.push_back(f);
            });
            wait = 0.3f;
        }
        break;
    }
    case TraderChoice::Discard: {
        int k = c.goods[0];
        float x, y, r;
        handChip(p, k, x, y, r);
        inBank[k]++;
        flyChip(k, x, y, r, bankX(k), bankY() - tr::chipThickness(BANK_R) * std::min(7, shownBank(k)), BANK_R, 0, [this, k] { inBank[k]--; });
        snd.play(SoundFX::Snap, 0.6f);
        wait = 0.3f;
        break;
    }
    default:
        break;
    }
    if (game->finalRound && !finalAnnounced) {   // 有人到 15 分：這一輪走完就結束
        finalAnnounced = true;
        queue(wait, {});
        queue(1.4f, [this] {
            showBanner("有人到 " + std::to_string(config::traderWinPoints) + " 分！這一輪走完就結束", 1.4f);
            SoundCenter::get().play(SoundFX::Turn);
        });
        wait = 0;
    }
    queue(wait, {});
    queue(0, [this] { afterAction(); });
}

void TraderScene::afterAction() {
    if (game->over) return;   // 步驟播完後父類別會打開計分紙
    if (game->needDiscard()) {
        if (game->current == 0) {
            showBanner("貨太多了：點你的籌碼放回", 1.2f);
            return;
        }
        queue(0.25f, [this] { doChoice(planTraderAI(*game, difficulty, aiRng)); });
        return;
    }
    startTurn();
}

// ----- 版面 -----
// 電腦的座位墊：在右邊由上往下排（交易所托盤的上面）；人越少，每張墊子越高、裡面畫越大
Rect TraderScene::seatRect(int p) const {
    const float TOP = 8, BOTTOM = 362, GAP = 8;
    int n = game ? game->players - 1 : 1;
    float h = std::min(150.f, (BOTTOM - TOP - (n - 1) * GAP) / n);
    return {690, TOP + (p - 1) * (h + GAP), 576, h};
}
// 座位墊裡面的東西都乘上 u（座位墊的放大倍率）
void TraderScene::handChip(int p, int k, float& x, float& y, float& r) const {
    if (p == 0) { x = 548 + k * 60.f; y = 652; r = 22; return; }
    Rect s = seatRect(p);
    float u = seatScale(p);
    x = s.x + 100 * u + k * 46 * u;
    y = s.y + s.h - 20 * u;
    r = 15 * u;
}
Rect TraderScene::tableauRect(int p, int good, int i) const {
    if (p == 0) return {104 + good * 76.f, 498 + i * 14.f, 66, 92};
    Rect s = seatRect(p);
    float u = seatScale(p);
    return {s.x + 86 * u + good * 46 * u, s.y + 10 * u, 40 * u, 54 * u};
}
Rect TraderScene::reservedRect(int p, int i) const {
    if (p == 0) return {898 + i * 88.f, 506, 78, 109};
    Rect s = seatRect(p);
    float u = seatScale(p);
    return {s.x + 332 * u + i * 46 * u, s.y + 10 * u, 40 * u, 54 * u};
}
void TraderScene::sealPos(int p, float& x, float& y) const {
    if (p == 0) { x = 52; y = 536; return; }
    Rect s = seatRect(p);
    float u = seatScale(p);
    x = s.x + 42 * u;
    y = s.y + 36 * u;
}

bool TraderScene::marketAt(float x, float y, int& tier, int& slot) const {
    for (int t = 0; t < TIERS; ++t)
        for (int s = 0; s < MARKET; ++s)
            if (marketRect(t, s).contains(x, y) && !game->market[t][s].empty()) { tier = t; slot = s; return true; }
    return false;
}
int TraderScene::deckAt(float x, float y) const {
    for (int t = 0; t < TIERS; ++t)
        if (deckRect(t).contains(x, y)) return t;
    return -1;
}
int TraderScene::bankAt(float x, float y) const {
    for (int k = 0; k < TOKEN_KINDS; ++k)
        if (std::fabs(x - bankX(k)) < BANK_R + 10 && y > bankY() - BANK_R - 44 && y < bankY() + BANK_R + 4) return k;
    return -1;
}
int TraderScene::reservedAt(float x, float y) const {
    for (int i = 0; i < (int)game->p[0].reserved.size(); ++i)
        if (reservedRect(0, i).contains(x, y)) return i;
    return -1;
}
int TraderScene::myChipAt(float x, float y) const {
    for (int k = 0; k < TOKEN_KINDS; ++k) {
        float cx, cy, r;
        handChip(0, k, cx, cy, r);
        if (std::fabs(x - cx) < r + 4 && y > cy - 70 && y < cy + 8) return k;
    }
    return -1;
}
bool TraderScene::hidden(int id) const { return std::find(hiddenCards.begin(), hiddenCards.end(), id) != hiddenCards.end(); }
float TraderScene::appearAlpha(int id) const {
    for (auto& a : appear)
        if (a.id == id) return clampf(a.t / 0.3f, 0, 1);
    return 1;
}
int TraderScene::pickedCount(int k) const { return (int)std::count(picked.begin(), picked.end(), k); }

// ----- 更新與輸入 -----
void TraderScene::updateTable(float dt) {
    float k = dt;
    // 飛行中的配件：籌碼快一點、卡片慢一點
    std::vector<std::function<void()>> landed;
    for (auto& f : flies) {
        float dur = f.kind == Fly::Chip ? 0.42f : (f.kind == Fly::BuyerTile ? 0.8f : 0.55f);
        f.t += k / dur;
        if (f.t >= 1 && f.land) {
            landed.push_back(f.land);
            f.land = nullptr;
        }
    }
    flies.erase(std::remove_if(flies.begin(), flies.end(), [](const Fly& f) { return f.t >= 1; }), flies.end());
    for (auto& fn : landed) fn();
    for (auto& a : appear) a.t += k;
    appear.erase(std::remove_if(appear.begin(), appear.end(), [](const Appear& a) { return a.t > 0.3f; }), appear.end());
    for (float& p : pulse) p = std::max(0.f, p - dt * 1.2f);
}

void TraderScene::onPlayMouseDown(float x, float y, int button) {
    if (!game || !myTurn()) return;
    auto& snd = SoundCenter::get();
    TraderChoice c;
    // ---- 貨太多：只能放回 ----
    if (game->needDiscard()) {
        int k = myChipAt(x, y);
        if (button == 1 && k >= 0 && game->p[0].tokens[k] > 0) {
            c.kind = TraderChoice::Discard;
            c.goods = {k};
            doChoice(c);
        }
        return;
    }
    int tier, slot;
    // ---- 右鍵：簽約，或把選好的貨放回去 ----
    if (button == 2) {
        int pb = bankAt(x, y);
        if (pb >= 0 && pickedCount(pb) > 0) {   // 右鍵點已經選的那堆：放回一個
            picked.erase(std::find(picked.begin(), picked.end(), pb));
            snd.play(SoundFX::Click, 0.4f, 0.8f);
            return;
        }
        int d = deckAt(x, y);
        bool onMarket = marketAt(x, y, tier, slot);
        if (onMarket || d >= 0) {
            if (!onMarket) { tier = d; slot = -1; }
            if (game->canReserve(tier, slot)) {
                c.kind = TraderChoice::Reserve;
                c.tier = tier;
                c.slot = slot;
                doChoice(c);
            } else {
                snd.play(SoundFX::Fail, 0.5f);
                showBanner("最多只能簽 3 張", 1.0f);
            }
        } else {
            picked.clear();
        }
        return;
    }
    if (button != 1) return;
    // ---- 交易所：點選要進的貨 ----
    int b = bankAt(x, y);
    if (b >= 0) {
        if (b == SILVER) {
            snd.play(SoundFX::Fail, 0.4f);
            showBanner("銀元只能靠簽約拿到", 1.0f);
            return;
        }
        if (pickedCount(b) > 0) {   // 再點一次同一種：能拿兩個就拿兩個，不然就放回去
            if (picked.size() == 1 && game->canTakeTwo(b)) {
                c.kind = TraderChoice::TakeTwo;
                c.goods = {b};
                doChoice(c);
            } else {
                picked.erase(std::find(picked.begin(), picked.end(), b));
                snd.play(SoundFX::Click, 0.4f, 0.8f);
            }
            return;
        }
        if (game->bank[b] <= 0) {
            snd.play(SoundFX::Fail, 0.4f);
            return;
        }
        picked.push_back(b);
        snd.play(SoundFX::Click, 0.6f, 1.1f);
        int need = std::min(3, game->goodsAvailable());
        if ((int)picked.size() >= need) {   // 湊滿就進貨
            if (need == 1 && game->canTakeTwo(b)) return;   // 只剩一種貨：等第二下決定拿 1 個還是 2 個
            c.kind = TraderChoice::TakeDiff;
            c.goods = picked;
            doChoice(c);
        }
        return;
    }
    // ---- 市場：開業 ----
    if (marketAt(x, y, tier, slot)) {
        if (game->canBuyMarket(tier, slot)) {
            c.kind = TraderChoice::Buy;
            c.tier = tier;
            c.slot = slot;
            doChoice(c);
        } else {
            snd.play(SoundFX::Fail, 0.5f);
            showBanner("還買不起 · 右鍵可以先簽約", 1.0f);
        }
        return;
    }
    int d = deckAt(x, y);
    if (d >= 0) {   // 牌堆只能簽約
        if (game->canReserve(d, -1)) {
            c.kind = TraderChoice::Reserve;
            c.tier = d;
            c.slot = -1;
            doChoice(c);
        } else {
            snd.play(SoundFX::Fail, 0.5f);
        }
        return;
    }
    int r = reservedAt(x, y);
    if (r >= 0) {   // 簽約的卡：開業
        if (game->canBuyReserved(r)) {
            c.kind = TraderChoice::Buy;
            c.reserved = r;
            doChoice(c);
        } else {
            snd.play(SoundFX::Fail, 0.5f);
            showBanner("還買不起", 0.9f);
        }
        return;
    }
    picked.clear();
}

void TraderScene::onPlayKey(int k) {
    if (k == ALLEGRO_KEY_ESCAPE) picked.clear();
}

// ----- 繪圖 -----
void TraderScene::drawSeal(float x, float y, float r, int p, bool active) {
    al_draw_filled_circle(x + 1.5f, y + 2.5f, r, rgba(40, 24, 10, 0.18f));
    al_draw_filled_circle(x, y, r, playerColor(p));
    al_draw_circle(x, y, r * 0.84f, rgba(255, 246, 226, 0.55f), 1.2f);
    ALLEGRO_FONT* f = FontCenter::get()[FontRole::Mid];
    al_draw_text(f, rgb(255, 248, 232), x, y - al_get_font_line_height(f) / 2.f - 1, ALLEGRO_ALIGN_CENTRE, SEAL[p]);
    if (active) al_draw_circle(x, y, r + 4, withAlpha(brass(), 0.9f), 2);
}

void TraderScene::drawMarket() {
    auto& dc = DataCenter::get();
    bool mine = myTurn() && !game->needDiscard();
    for (int t = 0; t < TIERS; ++t) {
        Rect d = deckRect(t);
        tr::deck(d, t, (int)game->deck[t].size());
        if (mine && d.contains(dc.mouseX, dc.mouseY) && game->canReserve(t, -1)) hairline({d.x - 4, d.y - 14, d.w + 8, d.h + 18}, brass(), 8);
        for (int s = 0; s < MARKET; ++s) {
            Rect r = marketRect(t, s);
            const ShopCard& c = game->market[t][s];
            if (c.empty() || hidden(c.id)) {
                hairline(r, line(0.12f), 6);
                if (c.empty()) continue;
            }
            float a = appearAlpha(c.id);
            if (a <= 0) { hairline(r, line(0.12f), 6); continue; }
            bool hov = mine && r.contains(dc.mouseX, dc.mouseY);
            bool afford = mine && game->canAfford(0, c);
            float lift = hov ? 5.f : 0.f;
            Rect q = {r.x, r.y - lift - (1 - a) * 10, r.w, r.h};
            tr::card(q, c, a);
            if (afford) hairline({q.x - 3, q.y - 3, q.w + 6, q.h + 6}, withAlpha(brass(), hov ? 1.f : 0.6f), 8);
        }
    }
}

void TraderScene::drawBuyers() {
    for (int i = 0; i < (int)shownBuyers.size(); ++i) tr::buyer(buyerRect(i), shownBuyers[i]);
}

void TraderScene::drawBank() {
    auto& dc = DataCenter::get();
    float clk = (float)dc.clock;
    // 交易所的托盤：深綠色絨布 + 木框
    Rect tray = trayRect();
    al_draw_filled_rounded_rectangle(tray.x - 8, tray.y - 8, tray.x + tray.w + 8, tray.y + tray.h + 8, 16, 16, rgb(150, 104, 62));
    al_draw_rounded_rectangle(tray.x - 7, tray.y - 7, tray.x + tray.w + 7, tray.y + tray.h + 7, 15, 15, rgba(255, 230, 190, 0.35f), 1.2f);
    al_draw_filled_rounded_rectangle(tray.x, tray.y, tray.x + tray.w, tray.y + tray.h, 10, 10, rgb(36, 72, 58));
    al_draw_rounded_rectangle(tray.x + 6, tray.y + 6, tray.x + tray.w - 6, tray.y + tray.h - 6, 7, 7, rgba(214, 178, 104, 0.35f), 1);
    // 右邊：第幾輪（最後一輪變紅）
    std::string rd = game->finalRound ? "最後一輪" : "第 " + std::to_string(game->round) + " 輪";
    al_draw_text(FontCenter::get()[FontRole::ButtonSmall], game->finalRound ? rgb(255, 170, 150) : rgb(255, 236, 190),
                 tray.x + tray.w - 16, tray.y + tray.h / 2 - 12, ALLEGRO_ALIGN_RIGHT, rd.c_str());
    bool mine = myTurn() && !game->needDiscard();
    for (int k = 0; k < TOKEN_KINDS; ++k) {
        float x = bankX(k), y = bankY();
        int n = shownBank(k);
        bool hov = mine && bankAt(dc.mouseX, dc.mouseY) == k && k != SILVER;
        // 絨布上的影子
        al_draw_filled_ellipse(x + 4, y + 4, BANK_R * 1.02f, BANK_R * 0.96f, rgba(0, 0, 0, 0.28f));
        if (n > 0) tr::chip(x, y, BANK_R, k, std::min(7, n));
        else al_draw_circle(x, y - 5, BANK_R, rgba(255, 255, 255, 0.15f), 1.2f);
        float top = y - tr::chipThickness(BANK_R) * std::min(7, std::max(0, n));
        if (hov && n > 0) hairline({x - BANK_R - 5, top - BANK_R * 2 - 6, BANK_R * 2 + 10, BANK_R * 2 + 12 + (y - top)}, withAlpha(brass(), 0.9f), BANK_R);
        // 選中的貨：浮在那一疊上面
        for (int j = 0; j < pickedCount(k); ++j) {
            float py = top - 22 - j * 9.f + 2 * std::sin(clk * 4 + j);
            tr::chip(x, py, BANK_R, k, 1);
            al_draw_circle(x, py - tr::chipThickness(BANK_R), BANK_R + 3, brass(), 2.5f);
        }
        std::string s = std::to_string(std::max(0, n + pickedCount(k)));
        al_draw_text(FontCenter::get()[FontRole::SerifSmall], rgba(250, 240, 214, 0.9f), x, y + BANK_R + 2, ALLEGRO_ALIGN_CENTRE, s.c_str());
    }
}

// 電腦的座位墊：印章、分數、開了幾家店、手上的籌碼、簽約的卡
void TraderScene::drawSeats() {
    auto& fc = FontCenter::get();
    double t = DataCenter::get().clock;
    for (int p = 1; p < game->players; ++p) {
        Rect r = seatRect(p);
        const TraderPlayer& pl = game->p[p];
        bool active = game->current == p && !game->over && phase == Phase::Play;
        al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 10, 10, rgb(253, 247, 233));
        al_draw_filled_rounded_rectangle(r.x, r.y, r.x + 6, r.y + r.h, 3, 3, playerColor(p));
        hairline(r, line(0.7f), 10);
        if (pulse[p] > 0) {
            additive();
            al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 10, 10, rgba(190, 160, 108, 0.12f * pulse[p]));
            normal();
        }
        if (active) hairline({r.x - 4, r.y - 4, r.w + 8, r.h + 8}, withAlpha(brass(), 0.8f), 12);
        float u = seatScale(p);
        float sx, sy;
        sealPos(p, sx, sy);
        drawSeal(sx, sy, 25 * u, p, active);
        al_draw_text(fc[FontRole::Serif], textMain(), sx, sy + 27 * u, ALLEGRO_ALIGN_CENTRE, std::to_string(pl.points).c_str());
        if (!pl.buyers.empty()) {   // 迎來的大買家：小禮帽 × 位數（在簽約卡的右邊）
            Rect q = reservedRect(p, 2);
            float hx = q.x + q.w + 26 * u, hy = q.y + q.h / 2;
            al_draw_filled_rectangle(hx - 10, hy + 6, hx + 10, hy + 8, textMain());
            al_draw_filled_rectangle(hx - 6, hy - 6, hx + 6, hy + 6, textMain());
            al_draw_text(fc[FontRole::Small], textMain(), hx + 14, hy - 10, 0, ("×" + std::to_string(pl.buyers.size())).c_str());
        }
        if (active && focus.empty() && busy()) {   // 正在想：印章旁邊冒出「…」
            float bx = sx + 32, by = sy - 30;
            al_draw_filled_rounded_rectangle(bx - 4, by - 9, bx + 30, by + 9, 9, 9, rgba(255, 252, 244, 0.97f));
            for (int i = 0; i < 3; ++i) {
                float a = 0.3f + 0.7f * (0.5f + 0.5f * (float)std::sin(t * 6 - i * 0.9));
                al_draw_filled_circle(bx + 4 + i * 9.f, by, 2.6f, withAlpha(playerColor(p), a));
            }
        }
        // 開了幾家店（每種貨一張小卡，上面寫張數）
        for (int g = 0; g < GOODS; ++g) {
            Rect m = tableauRect(p, g, 0);
            int n = pl.bonus[g] - inBonus[p][g];
            if (n <= 0) { hairline(m, line(0.12f), 3); continue; }
            al_draw_filled_rounded_rectangle(m.x, m.y, m.x + m.w, m.y + m.h, 3, 3, tr::goodColor(g));
            al_draw_rounded_rectangle(m.x, m.y, m.x + m.w, m.y + m.h, 3, 3, rgba(60, 40, 20, 0.45f), 1);
            ALLEGRO_COLOR tc = (g == 0 || g == 4) ? rgb(60, 44, 28) : rgb(255, 255, 255);
            al_draw_text(fc[FontRole::Serif], tc, m.cx(), m.cy() - 16, ALLEGRO_ALIGN_CENTRE, std::to_string(n).c_str());
        }
        // 手上的籌碼（小小一疊，右上角寫個數）
        for (int k = 0; k < TOKEN_KINDS; ++k) {
            float x, y, cr;
            handChip(p, k, x, y, cr);
            int n = shownTokens(p, k);
            if (n <= 0) { al_draw_circle(x, y - 2, cr, line(0.1f), 1); continue; }
            tr::chip(x, y, cr, k, std::min(4, n));
            al_draw_text(fc[FontRole::Small], textMain(), x + cr + 3, y - cr - 8, 0, std::to_string(n).c_str());   // 個數寫在右邊
        }
        // 簽約的卡（背面）
        int nr = (int)pl.reserved.size() - inReserved[p];
        for (int i = 0; i < 3; ++i) {
            Rect q = reservedRect(p, i);
            if (i < nr) tr::cardBack(q, pl.reserved[i].tier);
            else hairline(q, line(0.1f), 3);
        }
    }
}

void TraderScene::drawMine() {
    auto& fc = FontCenter::get();
    auto& dc = DataCenter::get();
    const TraderPlayer& me = game->p[0];
    bool turn = game->current == 0 && !game->over && phase == Phase::Play;
    bool discard = myTurn() && game->needDiscard();
    bool mine = myTurn() && !discard;
    // 印章與分數
    drawSeal(52, 536, 26, 0, turn);
    if (pulse[0] > 0) {
        additive();
        al_draw_filled_circle(52, 536, 34, rgba(190, 160, 108, 0.12f * pulse[0]));
        normal();
    }
    al_draw_text(fc[FontRole::SerifBig], textMain(), 52, 566, ALLEGRO_ALIGN_CENTRE, std::to_string(me.points).c_str());
    al_draw_text(fc[FontRole::Tiny], textSub(), 52, 614, ALLEGRO_ALIGN_CENTRE, "分");
    if (!me.buyers.empty()) {   // 迎來的大買家：小禮帽 × 位數
        al_draw_filled_rectangle(42, 646, 62, 648, textMain());
        al_draw_filled_rectangle(46, 634, 58, 646, textMain());
        al_draw_text(fc[FontRole::Tiny], textMain(), 66, 636, 0, ("×" + std::to_string(me.buyers.size())).c_str());
    }
    // 開的店：照貨物分成五疊，往下錯開排
    for (int g = 0; g < GOODS; ++g) {
        int i = 0;
        for (const ShopCard& c : me.cards) {
            if (c.bonus != g || hidden(c.id)) continue;
            Rect r = tableauRect(0, g, i++);
            al_draw_filled_rounded_rectangle(r.x + 1, r.y + 2, r.x + r.w + 1, r.y + r.h + 2, 5, 5, rgba(60, 40, 20, 0.12f));
            tr::card(r, c);
        }
        if (i == 0) {
            Rect r = tableauRect(0, g, 0);
            hairline(r, line(0.12f), 5);
            tr::goodIcon(g, r.cx(), r.cy(), 26, 0.3f);
        }
    }
    // 手上的籌碼
    int total = me.tokenCount();
    std::string cap = "籌碼 " + std::to_string(total) + " / " + std::to_string(config::traderHandLimit);
    al_draw_text(fc[FontRole::Tiny], total > config::traderHandLimit ? warn() : textSub(), 526, 578, 0, cap.c_str());
    for (int k = 0; k < TOKEN_KINDS; ++k) {
        float x, y, r;
        handChip(0, k, x, y, r);
        int n = shownTokens(0, k);
        bool hov = discard && myChipAt(dc.mouseX, dc.mouseY) == k && n > 0;
        if (n > 0) al_draw_filled_ellipse(x + 3, y + 3, r, r * 0.95f, rgba(40, 24, 10, 0.16f));
        if (n > 0) tr::chip(x, y - (hov ? 6.f : 0.f), r, k, std::min(8, n));
        else al_draw_circle(x, y - 4, r, line(0.12f), 1);
        if (hov) al_draw_circle(x, y - 6 - tr::chipThickness(r) * (std::min(8, n)), r + 3, warn(), 2);
        if (n > 0) al_draw_text(fc[FontRole::SerifSmall], textMain(), x, y + r - 2, ALLEGRO_ALIGN_CENTRE, std::to_string(n).c_str());
    }
    // 簽約的卡
    for (int i = 0; i < MAX_RESERVED; ++i) {
        Rect r = reservedRect(0, i);
        if (i >= (int)me.reserved.size() || hidden(me.reserved[i].id)) {
            hairline(r, line(0.1f), 6);
            if (i == 0 && me.reserved.empty()) al_draw_text(fc[FontRole::Tiny], textSub(), r.cx(), r.cy() - 8, ALLEGRO_ALIGN_CENTRE, "簽約");
            continue;
        }
        bool hov = mine && r.contains(dc.mouseX, dc.mouseY);
        Rect q = {r.x, r.y - (hov ? 5.f : 0.f), r.w, r.h};
        al_draw_filled_rounded_rectangle(q.x + 2, q.y + 4, q.x + q.w + 2, q.y + q.h + 4, 6, 6, rgba(60, 40, 20, 0.14f));
        tr::card(q, me.reserved[i]);
        if (mine && game->canAfford(0, me.reserved[i])) hairline({q.x - 3, q.y - 3, q.w + 6, q.h + 6}, withAlpha(brass(), hov ? 1.f : 0.6f), 8);
    }
}

void TraderScene::drawFlies() {
    for (auto& f : flies) {
        if (f.t < 0) continue;
        float e = easeOut(std::min(1.f, f.t));
        float x = f.x0 + (f.x1 - f.x0) * e, y = f.y0 + (f.y1 - f.y0) * e, s = f.s0 + (f.s1 - f.s0) * e;
        float arc = std::sin(e * PI);
        switch (f.kind) {
        case Fly::Chip: tr::chip(x, y - arc * 46, s, f.chipKind); break;
        case Fly::Face: tr::card({x, y - arc * 36, s, s * 1.4f}, f.card); break;
        case Fly::Back: tr::cardBack({x, y - arc * 36, s, s * 1.4f}, f.tier); break;
        case Fly::BuyerTile: tr::buyer({x, y - arc * 60, s, s}, f.buyer, 1 - 0.6f * std::max(0.f, e - 0.6f) / 0.4f); break;
        }
    }
}

// 只在需要時出現的一句說明
void TraderScene::drawTips() {
    if (rules->isOpen()) return;
    auto& dc = DataCenter::get();
    float mx = dc.mouseX, my = dc.mouseY;
    bool mine = myTurn();
    if (mine && game->needDiscard()) {
        int extra = game->p[0].tokenCount() - config::traderHandLimit;
        tooltip("貨太多了：點你的籌碼放回（還要放 " + std::to_string(extra) + " 個）");
        return;
    }
    int tier, slot;
    if (marketAt(mx, my, tier, slot)) {
        const ShopCard& c = game->market[tier][slot];
        std::string head = std::string(goodName(c.bonus)) + tierName(c.tier) + (c.points ? " · " + std::to_string(c.points) + " 分" : "");
        if (!mine) { tooltip(head); return; }
        if (game->canAfford(0, c)) {
            std::array<int, TOKEN_KINDS> pay;
            game->payment(0, c, pay);
            tooltip(head + " · 左鍵開業（付 " + goodsList(pay) + "）· 右鍵簽約");
        } else {
            int shortBy = 0;
            for (int g = 0; g < GOODS; ++g) shortBy += std::max(0, c.cost[g] - game->p[0].bonus[g] - game->p[0].tokens[g]);
            shortBy -= game->p[0].tokens[SILVER];
            tooltip(head + " · 還差 " + std::to_string(shortBy) + " 個 · 右鍵簽約（+1 銀元）");
        }
        return;
    }
    int d = deckAt(mx, my);
    if (d >= 0) { tooltip(std::string(tierName(d)) + "牌堆 · 剩 " + std::to_string(game->deck[d].size()) + " 張 · 點一下簽下最上面那張"); return; }
    int b = bankAt(mx, my);
    if (b >= 0) {
        if (b == SILVER) tooltip("銀元：萬用，可以當任何一種貨付 · 只能靠簽約拿到");
        else if (mine && !picked.empty()) {
            int need = std::min(3, game->goodsAvailable()) - (int)picked.size();
            tooltip(pickedCount(b) ? (picked.size() == 1 && game->canTakeTwo(b) ? "再點一下：拿兩個" + std::string(goodName(b)) + " · 右鍵：放回去"
                                                                                 : "再點一下或右鍵：放回去")
                                   : "再選 " + std::to_string(need) + " 種不同的貨 · 右鍵點選過的可以放回去");
        } else
            tooltip(std::string(goodName(b)) + "：桌上 " + std::to_string(game->bank[b]) + " 個 · 點三種不同的各拿 1 個，或同一種點兩下拿 2 個（要剩 4 個以上）");
        return;
    }
    for (int i = 0; i < (int)shownBuyers.size(); ++i)
        if (buyerRect(i).contains(mx, my)) {
            std::array<int, TOKEN_KINDS> n{};
            for (int g = 0; g < GOODS; ++g) n[g] = shownBuyers[i].need[g];
            tooltip("洋行大買家：店湊到 " + goodsList(n) + " 家，回合結束時上門 · +" + std::to_string(config::traderBuyer) + " 分");
            return;
        }
    int r = reservedAt(mx, my);
    if (r >= 0 && mine) { tooltip(game->canAfford(0, game->p[0].reserved[r]) ? "左鍵開業" : "簽約的卡：買得起時再來開"); return; }
    for (int p = 1; p < game->players; ++p)
        if (seatRect(p).contains(mx, my)) {
            const TraderPlayer& pl = game->p[p];
            tooltip(playerName(p) + "：" + std::to_string(pl.points) + " 分 · " + std::to_string(pl.cards.size()) + " 家店 · 籌碼 " +
                    std::to_string(pl.tokenCount()) + " 個 · 簽約 " + std::to_string(pl.reserved.size()) + " 張 · 大買家 " + std::to_string(pl.buyers.size()) + " 位");
            return;
        }
}

void TraderScene::drawPlay() {
    // 陰影（放在桌上的東西）
    shadow.begin();
    for (int t = 0; t < TIERS; ++t) {
        Rect d = deckRect(t);
        al_draw_filled_rounded_rectangle(d.x + 3, d.y + 6, d.x + d.w + 3, d.y + d.h + 8, 6, 6, rgb(0, 0, 0));
        for (int s = 0; s < MARKET; ++s) {
            Rect r = marketRect(t, s);
            if (!game->market[t][s].empty()) al_draw_filled_rounded_rectangle(r.x + 3, r.y + 6, r.x + r.w + 3, r.y + r.h + 7, 6, 6, rgb(0, 0, 0));
        }
    }
    for (int i = 0; i < (int)shownBuyers.size(); ++i) {
        Rect r = buyerRect(i);
        al_draw_filled_rounded_rectangle(r.x + 3, r.y + 5, r.x + r.w + 3, r.y + r.h + 6, 5, 5, rgb(0, 0, 0));
    }
    Rect tray = trayRect();
    al_draw_filled_rounded_rectangle(tray.x - 6, tray.y, tray.x + tray.w + 14, tray.y + tray.h + 16, 16, 16, rgb(0, 0, 0));
    for (int p = 1; p < game->players; ++p) {
        Rect r = seatRect(p);
        al_draw_filled_rounded_rectangle(r.x + 4, r.y + 10, r.x + r.w + 4, r.y + r.h + 12, 10, 10, rgb(0, 0, 0));
    }
    shadow.end(0.4f);

    // 木桌插畫上：先鋪一張米色紙，我的東西放在紙上（交易所托盤壓在紙上面）
    tr::paper({12, 486, 1256, 224});
    drawSeats();
    drawMarket();
    drawBuyers();
    drawBank();
    drawMine();
    drawPlayButtons();
    float pulseA = 0.6f + 0.4f * (float)std::sin(DataCenter::get().clock * 8);
    for (auto& r : focus) hairline({r.x - 5, r.y - 5, r.w + 10, r.h + 10}, withAlpha(brass(), pulseA), 9);
    drawFlies();
    for (auto& o : fx) o->draw();
    drawTips();
}

// ----- 開始畫面與計分 -----
void TraderScene::drawLogo(float x, float y, float size) { tr::mark(x + size / 2, y, size); }

void TraderScene::drawBackground() {
    tr::background();
}

void TraderScene::drawSetupArt() {
    // 像產品照：絨布托盤上一疊疊的籌碼、銀元、三張卡、一位大買家
    shadow.begin();
    al_draw_filled_rounded_rectangle(700, 188, 1214, 352, 18, 18, rgb(0, 0, 0));
    for (int i = 0; i < 3; ++i) al_draw_filled_rounded_rectangle(726 + i * 112.f, 418, 830 + i * 112.f, 568, 8, 8, rgb(0, 0, 0));
    al_draw_filled_rounded_rectangle(1066, 448, 1172, 556, 6, 6, rgb(0, 0, 0));
    shadow.end(0.45f);
    Rect tray = {694, 176, 512, 164};
    al_draw_filled_rounded_rectangle(tray.x - 9, tray.y - 9, tray.x + tray.w + 9, tray.y + tray.h + 9, 18, 18, rgb(150, 104, 62));
    al_draw_filled_rounded_rectangle(tray.x, tray.y, tray.x + tray.w, tray.y + tray.h, 12, 12, rgb(36, 72, 58));
    const int counts[GOODS] = {4, 6, 3, 5, 4};
    for (int k = 0; k < GOODS; ++k) {
        float x = 746 + k * 82.f;
        al_draw_filled_ellipse(x + 4, 312, 31, 29, rgba(0, 0, 0, 0.28f));
        tr::chip(x, 308, 30, k, counts[k]);
    }
    al_draw_filled_ellipse(1150, 316, 40, 38, rgba(0, 0, 0, 0.3f));
    tr::chip(1146, 312, 38, SILVER, 3);
    TraderGame g(4, 11);
    ShopCard cards[3] = {g.market[0][0], g.market[1][1], g.market[2][2]};
    for (int i = 0; i < 3; ++i) tr::card({722 + i * 112.f, 404 - (i == 1 ? 8.f : 0.f), 104, 146}, cards[i]);
    tr::buyer({1062, 440, 104, 104}, g.buyers[0]);
}

void TraderScene::fillScoreSheet(ScoreSheet& s) {
    std::vector<int> order;
    for (int p = 0; p < game->players; ++p) order.push_back(p);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
        const TraderPlayer &A = game->p[a], &B = game->p[b];
        return A.points != B.points ? A.points > B.points : A.cards.size() < B.cards.size();
    });
    int w = game->winnerIndex();
    s.win = (w == 0);
    s.headline = s.win ? "勝利" : playerName(w) + "獲勝";
    for (int p : order) {
        const TraderPlayer& pl = game->p[p];
        s.rows.push_back({playerName(p), std::to_string(pl.points) + " 分", p == 0 ? ink() : textSub(), p == 0});
    }
    // 最下面一行：同分時才說明為什麼他贏
    bool tie = order.size() > 1 && game->p[order[0]].points == game->p[order[1]].points;
    s.note = tie ? "同分：開的店比較少的贏" : "共 " + std::to_string(game->round) + " 輪";
}

std::unique_ptr<Scene> createTraderScene() {
    SoundCenter::get().music(SoundFX::TraderMusic);
    return std::make_unique<TraderScene>();
}
