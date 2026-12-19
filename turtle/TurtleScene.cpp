#include "TurtleScene.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/SoundCenter.h"
#include "TurtleArt.h"
#include "TurtleRuleBook.h"

using namespace gfx;
using namespace tableart;
namespace ta = turtleart;

namespace {
const float TS = 1.7f;                // 跑道上烏龜的大小
const float PI = 3.14159265f;
ALLEGRO_COLOR GREEN() { return rgb(44, 84, 70); }          // 這款遊戲的主色（卡背、標誌）

}  // namespace

// ----- 建構 -----
TurtleScene::TurtleScene()
    : TabletopScene(std::make_unique<TurtleRuleBook>(),
                    {"SHELL  RACE", "龜龜賽跑", "押哪隻烏龜會贏 · 疊在背上的會被一起載走", rgb(18, 104, 108)},
                    {{"對手", {"1 人", "2 人", "3 人"}, {}, &opponents},
                     {"難度",
                      {"簡單", "普通", "困難"},
                      {"電腦常常憑感覺亂押", "電腦會算每隻烏龜的勝率再下注", "電腦算得很精，荷葉和爛泥都放在最痛的地方"},
                      &difficulty}}) {
    oddsBtn = addPlayButton({870, 664, 118, 32}, "勝率", [this] { showOdds = !showOdds; }, true);
}

// 電腦玩家用編號當名字（對手 1、2、3），印章上也是這個數字
std::string TurtleScene::playerName(int p) const { return p == 0 ? "你" : "對手 " + std::to_string(p); }
std::string TurtleScene::playerSeal(int p) const { return playerName(p); }

// ----- 流程 -----
void TurtleScene::newGame() {
    auto& dc = DataCenter::get();
    unsigned seed = dc.argSeed ? (unsigned)dc.argSeed : std::random_device{}();
    game = std::make_unique<TurtleGame>(opponents + 2, seed);
    aiRng.seed(seed * 7 + 1);
    shown = game->board;
    hop.active = false;
    dieRoll = DieRoll{};
    rolledOrder.clear();
    tileFlies.clear();
    ripples.clear();
    coins.clear();
    for (float& f : trapFlash) f = 0;
    leader = -1;
    leaderPop = 0;
    tension = 0;
    aiTarget = -1;
    for (float& p : panelPulse) p = 0;
    cancelHeld();
    oddsDirty = true;
    oddsReady = false;
    SoundCenter::get().play(SoundFX::Deal);
    queue(0.9f, {});
    queue(0, [this] { startTurn(); });
}

// 自動展示：用困難電腦的想法代替玩家
void TurtleScene::autoMove() { doChoice(planTurtleAI(*game, 2, aiRng)); }

bool TurtleScene::myTurn() const { return phase == Phase::Play && game && !game->over && game->current == 0 && !busy(); }

void TurtleScene::cancelHeld() {
    heldCard = -1;
    holdingTile = false;
}

void TurtleScene::refreshOdds() {
    if (!oddsDirty || !game || busy()) return;
    odds = game->odds(1500);
    oddsDirty = false;
    oddsReady = true;
}

// 輪到下一位：你就等點擊；電腦就「想一下 → 做」
void TurtleScene::startTurn() {
    if (!game || game->over) return;
    int p = game->current;
    panelPulse[p] = 1;
    if (p == 0) {
        showBanner("你的回合", 0.8f);
        SoundCenter::get().play(SoundFX::Turn, 0.7f);
        return;
    }
    queue(0.25f, {});
    queue(0.6f, [this] {   // 想：算期望值，選最好的（畫面上先指出它要做什麼）
        aiChoice = planTurtleAI(*game, difficulty, aiRng);
        aiTarget = 1;
        SoundCenter::get().play(SoundFX::Aim, 0.6f);
    });
    queue(0, [this] {        // 做
        aiTarget = -1;
        doChoice(aiChoice);
    });
}

// 玩家和電腦都走這裡：TurtleChoice → TurtleAction → TurtleGame::perform()（多型）
void TurtleScene::doChoice(const TurtleChoice& c) {
    int p = game->current;
    int legValue = c.kind == TurtleChoice::Leg && game->canTakeLeg(c.color) ? game->legStack[c.color].back() : 0;
    TurtleBoard before = game->board;
    auto action = c.makeAction();
    if (!game->perform(*action)) {
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    cancelHeld();
    oddsDirty = true;
    float wait = 0.45f;

    switch (c.kind) {
    case TurtleChoice::Leg: {
        Rect r = legRect(c.color);
        tileFlies.push_back({0, c.color, legValue, p, r.x, r.y, 0});
        SoundCenter::get().play(SoundFX::Flip);
        break;
    }
    case TurtleChoice::Race: {
        float x0, y0;
        if (p == 0) { Rect r = cardRect(c.color); x0 = r.x; y0 = r.y; }
        else { Rect r = seatHandRect(p, 2); x0 = r.x; y0 = r.y; }   // 從電腦的手牌中間抽一張
        tileFlies.push_back({c.winner ? 1 : 2, c.color, 0, p, x0, y0, 0});
        SoundCenter::get().play(SoundFX::Flip);
        break;
    }
    case TurtleChoice::Tile:
        for (int s = 0; s < TRACK; ++s) { shown.tile[s] = game->board.tile[s]; shown.tileOwner[s] = game->board.tileOwner[s]; }
        SoundCenter::get().play(SoundFX::Snap);
        wait = 0.35f;
        break;
    case TurtleChoice::Roll: {
        // 1. 搖竹筒  2. 骰子跳出來、落在石盤上  3. 烏龜（連同背上的）一格一格跳過去
        const auto& m = game->lastMove;
        dieRoll = {game->lastColor, game->lastDie, 0, false};
        rolledOrder.push_back({game->lastColor, game->lastDie});
        hop = Hop{};
        hop.group = m.group;
        hop.from = m.from;
        for (int s = m.from + 1; s <= std::min(m.landed, TurtleBoard::CELLS - 1); ++s) hop.path.push_back(s);
        if (m.tileOwner >= 0) {                            // 踩到荷葉／爛泥：再前進或後退一格
            hop.trapIdx = (int)hop.path.size() - 1;
            hop.trapOwner = m.tileOwner;
            hop.path.push_back(m.to);
        }
        const float lead = SHAKE + FLY + 0.2f;             // 先等骰子落地
        hop.t = -lead;
        hop.active = true;
        shown = before;                                    // 把會動的那群烏龜從畫面上的跑道拿起來
        shown.count[m.from] = (signed char)(shown.count[m.from] - m.group.size());
        wait = lead + hop.path.size() * hop.perHop + 0.3f;
        queue(wait, {});
        queue(0, [this, p] {   // 落地：同步畫面；擲骰的人拿 1 元
            shown = game->board;
            hop.active = false;
            float x, y;
            coinPos(p, x, y);
            flyCoins(shakerX(), shakerY() - 90, p, 1);
            fx.push_back(std::make_unique<FloatingText>(x, y - 20, "+1", brass(), FontCenter::get()[FontRole::SerifSmall]));
            panelPulse[p] = std::max(panelPulse[p], 0.6f);
        });
        queue(0.2f, {});
        queue(0, [this] { afterAction(); });
        return;
    }
    }
    queue(wait, {});
    queue(0, [this] { afterAction(); });
}

void TurtleScene::afterAction() {
    if (game->legOver()) endLeg();
    else startTurn();
}

// 一段結束：結算單段下注；有烏龜衝過終點就接著結算終局下注
void TurtleScene::endLeg() {
    bool fin = game->board.anyFinished();
    int leg = game->leg;
    showBanner(fin ? "衝線！" : "第 " + std::to_string(leg) + " 段結束", 1.3f);
    SoundCenter::get().play(fin ? SoundFX::Trio : SoundFX::Turn);
    // 結算：每個人的輸贏加起來；金幣從「莊家」（bx, by）一枚一枚飛過去，輸的人飛回去
    auto payout = [this](const std::vector<TurtleGame::Payout>& pays, float bx, float by) {
        int delta[MAX_PLAYERS] = {};
        bool any[MAX_PLAYERS] = {};
        for (auto& p : pays) { delta[p.player] += p.delta; any[p.player] = true; }
        for (int p = 0; p < game->players; ++p) {
            if (!any[p]) continue;
            float x, y;
            coinPos(p, x, y);
            flyCoins(bx, by, p, delta[p], p * 0.12f);
            std::string s = delta[p] > 0 ? "+" + std::to_string(delta[p]) : std::to_string(delta[p]);
            fx.push_back(std::make_unique<FloatingText>(x, y - 20, s, delta[p] >= 0 ? brass() : warn(), FontCenter::get()[FontRole::Serif], 1.8f));
            panelPulse[p] = 1;
        }
        SoundCenter::get().play(SoundFX::Match);
    };
    queue(1.3f, {});
    queue(0.4f, [this] {   // 規則：一段結束時，跑道上的荷葉／爛泥全部收回（飛回主人手上）
        bool any = false;
        for (int s = 0; s < TRACK; ++s) {
            if (shown.tile[s] == 0) continue;
            float x, y;
            spaceCenter(s, x, y);
            tileFlies.push_back({3, 0, shown.tile[s], shown.tileOwner[s], x, y - 2, 0});
            shown.tile[s] = 0;
            shown.tileOwner[s] = -1;
            any = true;
        }
        if (any) SoundCenter::get().play(SoundFX::Snap, 0.7f, 1.2f);
    });
    queue(1.4f, [this, payout] {   // 荷葉還在飛的時候就結算（落地時已經回到手上）
        Rect mid = legRect(2);
        payout(game->scoreLeg(), mid.cx(), mid.cy());
        shown = game->board;
        rolledOrder.clear();   // 骰子放回骰筒
        oddsDirty = true;
    });
    if (fin) {
        queue(0.2f, [this] { showBanner("終局下注", 1.2f); });
        queue(1.3f, {});
        queue(2.0f, [this, payout] { payout(game->scoreRace(), 930, 440); });
        return;   // game->over = true → 步驟播完後父類別會打開計分紙
    }
    queue(0, [this] { startTurn(); });
}

// ----- 版面 -----
// 16 格沿著 6×4 的外圈排：下排往右 → 右邊往上 → 上排往左 → 左邊往下，終點線在左下角
void TurtleScene::spaceCenter(int s, float& x, float& y) const {
    if (s >= TRACK) {   // 衝過終點：放在終點線外面
        x = X0 - 46 - (s - TRACK) * 10.f;
        y = Y0 + 3 * T + 4;
        return;
    }
    int col, row;
    if (s <= 5) { col = s; row = 3; }
    else if (s <= 7) { col = 5; row = 3 - (s - 5); }
    else if (s <= 13) { col = 13 - s; row = 0; }
    else { col = 0; row = s - 13; }
    x = X0 + col * T + T / 2;
    y = Y0 + row * T + T / 2;
}

bool TurtleScene::faceLeft(int s) const { return s >= 8 && s < TRACK; }

// 從這格中心指向下一格中心；最後一格沒有下一格，就沿用「上一格 → 這格」的方向
float TurtleScene::forwardDir(int s) const {
    int a = s, b = s + 1;
    if (b >= TRACK) { a = s - 1; b = s; }
    float ax, ay, bx, by;
    spaceCenter(a, ax, ay);
    spaceCenter(b, bx, by);
    return std::atan2(by - ay, bx - ax);
}

Rect TurtleScene::spaceRect(int s) const {
    float x, y;
    spaceCenter(s, x, y);
    return {x - T / 2, y - T / 2, T, T};
}

// 電腦玩家坐在桌子對面：座位墊沿著最上緣置中排開（桌子是斜的，越上面看起來越小，所以墊子做大一點）
Rect TurtleScene::panelRect(int p) const {
    const float W = 340, GAP = 18;
    int n = game ? game->players - 1 : 1;
    float x0 = 640 - (n * W + (n - 1) * GAP) / 2;
    return {x0 + (p - 1) * (W + GAP), 6, W, 112};   // 不能超出桌面（y < 0 會被切掉）
}
// 座位墊裡面：左邊印章和錢；中間上排是手上的終局卡（背面）、下排是拿到的單段下注牌；右邊是荷葉／爛泥
Rect TurtleScene::seatHandRect(int p, int i) const {
    Rect r = panelRect(p);
    return {r.x + 100 + i * 20.f, r.y + 8 + std::fabs(i - 2.f) * 1.5f, 34, 46};
}
Rect TurtleScene::seatLegRect(int p, int i, int n) const {
    Rect r = panelRect(p);
    float step = n > 1 ? std::min(40.f, 150.f / (n - 1)) : 40.f;
    return {r.x + 100 + i * step, r.y + 60, 36, 46};
}
void TurtleScene::seatTilePos(int p, float& x, float& y) const {
    Rect r = panelRect(p);
    x = r.x + r.w - 38;
    y = r.y + 40;
}
void TurtleScene::tileHome(int p, float& x, float& y) const {
    if (p == 0) { x = tileHomeX(); y = tileHomeY(); }
    else seatTilePos(p, x, y);
}
bool TurtleScene::tileReturning(int p) const {
    for (auto& f : tileFlies)
        if (f.kind == 3 && f.player == p) return true;
    return false;
}
Rect TurtleScene::fanRect(bool winner, int i, int n) const {
    Rect m = matRect(winner), s = ta::raceSlot(m);
    float room = m.w - 28 - s.w;   // 第一張到最後一張之間可以用的寬度
    float step = n > 1 ? std::min(34.f, room / (n - 1)) : 0.f;
    return {s.x + i * step, s.y, s.w, s.h};
}

void TurtleScene::coinPos(int p, float& x, float& y) const {
    if (p == 0) { x = 150; y = 596; return; }
    Rect r = panelRect(p);
    x = r.x + 26;
    y = r.y + 92;
}

int TurtleScene::legAt(float x, float y) const {
    for (int c = 0; c < TURTLES; ++c)
        if (legRect(c).contains(x, y)) return c;
    return -1;
}
int TurtleScene::cardAt(float x, float y) const {
    for (int c = 0; c < TURTLES; ++c)
        if (cardRect(c).contains(x, y)) return c;
    return -1;
}
int TurtleScene::pileAt(float x, float y) const {
    for (int w = 0; w < 2; ++w)
        if (matRect(w == 1).contains(x, y)) return w;
    return -1;
}
int TurtleScene::spaceAt(float x, float y) const {
    for (int s = 0; s < TRACK; ++s)
        if (spaceRect(s).contains(x, y)) return s;
    return -1;
}
bool TurtleScene::shakerAt(float x, float y) const { return std::fabs(x - shakerX()) < 36 && y > shakerY() - 96 && y < shakerY() + 14; }

void TurtleScene::flyCoins(float x0, float y0, int player, int n, float delay) {
    float x, y;
    coinPos(player, x, y);
    int k = std::min(std::abs(n), 8);
    for (int i = 0; i < k; ++i) {
        float jx = (i % 3 - 1) * 6.f, d = -(delay + i * 0.09f);
        if (n > 0) coins.push_back({x0 + jx, y0, x + jx * 0.5f, y - 6, d});
        else coins.push_back({x + jx * 0.5f, y - 6, x0 + jx, y0, d});   // 輸錢：從玩家飛回去
    }
}
bool TurtleScene::tileHomeAt(float x, float y) const { return std::hypot(x - tileHomeX(), y - tileHomeY()) < 30; }

// ----- 更新與輸入 -----
void TurtleScene::updateTable(float dt) {
    float k = dt;
    auto& snd = SoundCenter::get();

    // ---- 擲骰：搖竹筒（喀啦喀啦）→ 骰子落地 ----
    if (dieRoll.t < SHAKE + FLY + 1) {
        float before = dieRoll.t;
        dieRoll.t += k;
        if (dieRoll.t < SHAKE && (int)(before * 14) != (int)(dieRoll.t * 14))
            snd.play(SoundFX::Click, 0.35f, 0.8f + 0.4f * frand());   // 骰子在竹筒裡撞來撞去
        if (!dieRoll.landed && dieRoll.t >= SHAKE + FLY) {
            dieRoll.landed = true;
            Rect s = diceSlot((int)rolledOrder.size() - 1);
            snd.play(SoundFX::Deal);
            spawnSparks(fx, s.cx(), s.cy(), 10, ta::color(dieRoll.color));
        }
    }
    // ---- 烏龜跳：每落地一次就濺起水波；踩到荷葉／爛泥時亮一下、主人拿錢 ----
    if (hop.active) {
        int before = (int)std::floor(hop.t / hop.perHop);
        hop.t += k;
        int after = (int)std::floor(hop.t / hop.perHop);
        if (hop.t > 0 && after != before && after >= 1 && after <= (int)hop.path.size()) {
            int s = hop.path[after - 1];
            float x, y;
            spaceCenter(s, x, y);
            addRipple(x, y + 10, 1);
            bool last = after == (int)hop.path.size();
            snd.play(SoundFX::Snap, last ? 0.8f : 0.5f, last ? 0.9f : 1.1f);
            if (after - 1 == hop.trapIdx && s < TRACK) {
                trapFlash[s] = 1;
                flyCoins(x, y, hop.trapOwner, 1);
                float ox, oy;
                coinPos(hop.trapOwner, ox, oy);
                fx.push_back(std::make_unique<FloatingText>(ox, oy - 40, "+1", brass(), FontCenter::get()[FontRole::SerifSmall]));
                snd.play(SoundFX::Aim, 0.8f, shown.tile[s] > 0 ? 1.3f : 0.7f);
            }
        }
    }
    for (float& f : trapFlash) f = std::max(0.f, f - k * 1.2f);
    // ---- 水波 ----
    for (auto& r : ripples) r.t += k;
    ripples.erase(std::remove_if(ripples.begin(), ripples.end(), [](const Ripple& r) { return r.t > 1.4f; }), ripples.end());
    rippleTimer -= dt;
    if (rippleTimer < 0) {   // 池面偶爾冒一圈（中間那塊水）
        rippleTimer = 0.9f + frand() * 1.4f;
        addRipple(X0 + T + 20 + frand() * (4 * T - 40), Y0 + T + 20 + frand() * (2 * T - 40), 0.6f);
    }
    // ---- 金幣 ----
    for (auto& c : coins) {
        float b = c.t;
        c.t += k / 0.55f;
        if (b < 1 && c.t >= 1) snd.play(SoundFX::Click, 0.25f, 1.6f);
    }
    coins.erase(std::remove_if(coins.begin(), coins.end(), [](const CoinFly& c) { return c.t >= 1; }), coins.end());
    // ---- 領先的烏龜換人了 → 旗子跳過去 ----
    if (game && !hop.active) {
        int rank[TURTLES];
        shown.ranking(rank);
        if (rank[0] != leader) {
            if (leader >= 0 && phase == Phase::Play) {
                leaderPop = 1;
                snd.play(SoundFX::Match, 0.6f, 1.2f);
            }
            leader = rank[0];
        }
    }
    leaderPop = std::max(0.f, leaderPop - k * 1.5f);
    // ---- 最後一顆骰子：慢慢暗下來 ----
    bool last = game && !game->over && phase == Phase::Play && game->diceLeft() == 1 && !hop.active;
    tension += ((last ? 1.f : 0.f) - tension) * std::min(1.f, dt * 2.5f);

    for (auto& f : tileFlies) f.t += k / 0.5f;
    tileFlies.erase(std::remove_if(tileFlies.begin(), tileFlies.end(), [](const TileFly& f) { return f.t >= 1; }), tileFlies.end());
    for (float& p : panelPulse) p = std::max(0.f, p - dt * 1.2f);
    if (oddsBtn) oddsBtn->selected = showOdds;
    if (showOdds) refreshOdds();
}

void TurtleScene::onPlayMouseDown(float x, float y, int button) {
    if (!game) return;
    if (button == 2) {   // 右鍵：拿著觀眾板 → 翻面；拿著卡 → 放回
        if (holdingTile) tileFace = -tileFace;
        else cancelHeld();
        return;
    }
    if (button != 1 || !myTurn()) return;
    TurtleChoice c;

    if (holdingTile) {   // 放觀眾板
        int s = spaceAt(x, y);
        if (s >= 0 && game->canPlaceTile(0, s)) {
            c.kind = TurtleChoice::Tile;
            c.space = s;
            c.face = tileFace;
            doChoice(c);
        } else {
            cancelHeld();
        }
        return;
    }
    if (heldCard >= 0) {   // 拿著終局下注卡 → 放到冠軍或墊底
        int w = pileAt(x, y);
        if (w >= 0) {
            c.kind = TurtleChoice::Race;
            c.color = heldCard;
            c.winner = (w == 1);
            doChoice(c);
            return;
        }
        int k = cardAt(x, y);
        if (k >= 0 && k != heldCard && game->canRaceBet(0, k)) heldCard = k;
        else cancelHeld();
        return;
    }
    int leg = legAt(x, y);
    if (leg >= 0 && game->canTakeLeg(leg)) {
        c.kind = TurtleChoice::Leg;
        c.color = leg;
        doChoice(c);
        return;
    }
    if (shakerAt(x, y) && game->canRoll()) {
        c.kind = TurtleChoice::Roll;
        doChoice(c);
        return;
    }
    int k = cardAt(x, y);
    if (k >= 0 && game->canRaceBet(0, k)) {
        heldCard = k;
        SoundCenter::get().play(SoundFX::Click, 0.6f);
        return;
    }
    if (tileHomeAt(x, y) && game->tilePos[0] < 0) {   // 拿起手上的觀眾板（已經放出去的要等這一段結束才會回來）
        holdingTile = true;
        SoundCenter::get().play(SoundFX::Click, 0.6f);
    }
}

void TurtleScene::onPlayKey(int k) {
    if (k == ALLEGRO_KEY_ESCAPE) { cancelHeld(); return; }
    if (k == ALLEGRO_KEY_O) { showOdds = !showOdds; return; }
    if ((k == ALLEGRO_KEY_R || k == ALLEGRO_KEY_F) && holdingTile) { tileFace = -tileFace; return; }
    if (k == ALLEGRO_KEY_SPACE && myTurn() && game->canRoll()) {
        TurtleChoice c;
        c.kind = TurtleChoice::Roll;
        doChoice(c);
    }
}

// ----- 繪圖 -----
void TurtleScene::drawBackground() { ta::background(); }

// 水波：一圈往外擴散、越來越淡
void TurtleScene::drawRipples() {
    for (auto& r : ripples) {
        float e = r.t / 1.4f, rad = (12 + 34 * e) * r.size;
        al_draw_ellipse(r.x, r.y, rad, rad * 0.42f, rgba(240, 255, 250, 0.6f * (1 - e)), 1.6f);
        if (e > 0.2f) al_draw_ellipse(r.x, r.y, rad * 0.6f, rad * 0.25f, rgba(240, 255, 250, 0.4f * (1 - e)), 1.2f);
    }
}

// 終點：紅色小木橋，橋面是黑白格紋
void TurtleScene::drawBridge() {
    float y = Y0 + 3 * T, x0 = X0 - 4, x1 = X0 + T + 4;
    ALLEGRO_COLOR red = rgb(204, 74, 52), redD = rgb(130, 42, 30);
    al_draw_filled_rounded_rectangle(x0, y - 4, x1, y + 10, 3, 3, redD);
    al_draw_filled_rounded_rectangle(x0, y - 9, x1, y + 5, 3, 3, red);
    for (int i = 0; i < 12; ++i) {
        float x = x0 + 8 + (x1 - x0 - 16) * i / 12.f, wd = (x1 - x0 - 16) / 12.f;
        al_draw_filled_rectangle(x, y - 6, x + wd, y - 2, i % 2 ? ink() : rgb(250, 246, 236));
        al_draw_filled_rectangle(x, y - 2, x + wd, y + 2, i % 2 ? rgb(250, 246, 236) : ink());
    }
    for (float px : {x0 + 4, x1 - 4}) {   // 兩端的柱子
        al_draw_filled_rectangle(px - 3, y - 28, px + 3, y + 2, red);
        al_draw_filled_rectangle(px - 5, y - 32, px + 5, y - 26, rgb(58, 46, 40));
    }
    al_draw_line(x0 + 4, y - 21, x1 - 4, y - 21, red, 3);
    al_draw_line(x0 + 4, y - 22.5f, x1 - 4, y - 22.5f, rgba(255, 210, 190, 0.5f), 1);
}

void TurtleScene::drawBoard() {
    drawRipples();
    auto& dc = DataCenter::get();
    int hov = spaceAt(dc.mouseX, dc.mouseY);
    for (int s = 0; s < TRACK; ++s) {   // 踏腳石
        float x, y;
        spaceCenter(s, x, y);
        ta::stone(x, y - 2, 84, 70, s * 37 + 11);
        if (holdingTile && game->canPlaceTile(0, s)) {   // 能放的石頭：一圈綠光
            float p = 0.5f + 0.5f * (float)std::sin(dc.clock * 5);
            al_draw_ellipse(x, y - 2, 45, 38, rgba(150, 230, 140, s == hov ? 0.95f : 0.35f + 0.3f * p), 2.5f);
        }
    }
    drawBridge();
    // 荷葉（+1）／爛泥（-1）：被踩到時亮一下、跳一下
    for (int s = 0; s < TRACK; ++s) {
        if (shown.tile[s] == 0) continue;
        float x, y;
        spaceCenter(s, x, y);
        float f = trapFlash[s];
        if (f > 0) {
            additive();
            ALLEGRO_COLOR g = shown.tile[s] > 0 ? rgba(170, 255, 150, 0.5f * f) : rgba(255, 140, 100, 0.5f * f);
            al_draw_filled_ellipse(x, y, 34 + 14 * (1 - f), 26 + 10 * (1 - f), g);
            normal();
        }
        ta::spectator(x, y - 2 - std::sin(f * PI) * 6, 25, shown.tile[s], shown.tileOwner[s], 1, forwardDir(s));
    }
}

void TurtleScene::drawStack(float x, float y, const std::vector<int>& ids, bool left, float lift, float squash) {
    ALLEGRO_TRANSFORM saved, t;
    bool squashed = squash > 0.01f;
    if (squashed) {   // 落地時壓扁一下再彈回來（以腳底為中心縮放）
        al_copy_transform(&saved, al_get_current_transform());
        al_identity_transform(&t);
        al_translate_transform(&t, -x, -(y - lift));
        al_scale_transform(&t, 1 + 0.12f * squash, 1 - 0.16f * squash);
        al_translate_transform(&t, x, y - lift);
        al_compose_transform(&t, &saved);
        al_use_transform(&t);
    }
    ta::turtleStack(x, y - lift, TS, ids, left);
    if (squashed) al_use_transform(&saved);
}

// 領先的烏龜頭上插一面小金旗
void TurtleScene::drawLeaderFlag(float x, float y) {
    double t = DataCenter::get().clock;
    float pop = std::sin(leaderPop * PI) * 18;
    y -= pop;
    al_draw_line(x, y, x, y - 32, rgb(90, 66, 40), 2);
    float wave = (float)std::sin(t * 6) * 3;
    al_draw_filled_triangle(x + 1, y - 32, x + 24 + wave, y - 27 + wave * 0.3f, x + 1, y - 20, rgb(240, 192, 70));
    al_draw_line(x + 1, y - 31, x + 22 + wave, y - 27 + wave * 0.3f, rgba(255, 250, 220, 0.6f), 1);
    al_draw_filled_circle(x, y - 33, 2.5f, rgb(240, 192, 70));
}

void TurtleScene::drawTurtles() {
    const float FEET = 16;   // 腳底比石頭中心低一點
    struct Item {
        float x, y, lift, squash;
        std::vector<int> ids;
        bool left;
    };
    std::vector<Item> items;
    for (int s = 0; s < TurtleBoard::CELLS; ++s) {
        if (shown.count[s] == 0) continue;
        Item it;
        spaceCenter(s, it.x, it.y);
        it.y += FEET;
        it.lift = 0;
        it.squash = 0;
        it.left = faceLeft(s);
        for (int i = 0; i < shown.count[s]; ++i) it.ids.push_back(shown.cell[s][i]);
        items.push_back(it);
    }
    if (hop.active) {   // 跳躍中的那一群：在兩格之間畫一條拋物線，落地時壓扁
        float t = std::max(0.f, hop.t);
        int n = (int)hop.path.size();
        int k = std::min(n, (int)(t / hop.perHop));
        float f = k >= n ? 0.f : t / hop.perHop - k;
        int a = k == 0 ? hop.from : hop.path[k - 1], b = k >= n ? hop.path[n - 1] : hop.path[k];
        if (k >= n) a = b;
        float ax, ay, bx, by;
        spaceCenter(a, ax, ay);
        spaceCenter(b, bx, by);
        float e = easeOut(f);
        float baseA = shown.count[a] * ta::stackStep(TS), baseB = shown.count[b] * ta::stackStep(TS);
        Item it;
        it.x = ax + (bx - ax) * e;
        it.y = ay + (by - ay) * e + FEET;
        it.lift = baseA + (baseB - baseA) * e + std::sin(f * PI) * 34;
        it.squash = 0;
        if (k >= n) it.squash = std::max(0.f, 1 - (t - n * hop.perHop) / 0.18f);
        else if (k > 0 && f < 0.2f) it.squash = 1 - f / 0.2f;
        it.left = faceLeft(b) || (b < a && b < TRACK);
        it.ids = hop.group;
        items.push_back(it);
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& p, const Item& q) { return p.y < q.y; });   // 遠的先畫
    shadow.begin();
    for (auto& it : items) ta::turtleShadow(it.x, it.y, TS * (1 - std::min(0.4f, it.lift / 200)));
    shadow.end(0.4f);
    for (auto& it : items) drawStack(it.x, it.y, it.ids, it.left, it.lift, it.squash);

    // 領先的烏龜：在牠背上插旗（跳的時候先不畫，落地後才換人）
    if (!hop.active && leader >= 0) {
        for (int s = 0; s < TurtleBoard::CELLS; ++s)
            for (int i = 0; i < shown.count[s]; ++i)
                if (shown.cell[s][i] == leader) {
                    float x, y;
                    spaceCenter(s, x, y);
                    drawLeaderFlag(x - (faceLeft(s) ? -4.f : 4.f), y + FEET - i * ta::stackStep(TS) - 34 * TS * 0.8f);
                }
    }
}

void TurtleScene::drawDice() {
    auto& dc = DataCenter::get();
    auto& fc = FontCenter::get();
    bool hov = myTurn() && game->canRoll() && shakerAt(dc.mouseX, dc.mouseY);
    bool aim = aiTarget >= 0 && aiChoice.kind == TurtleChoice::Roll;
    int rolled = (int)rolledOrder.size();

    // 石盤：擲出來的骰子依序排好
    ta::tray(trayX(), trayY() + 4, 280);
    for (int i = 0; i < 5; ++i) {
        Rect s = diceSlot(i);
        if (i >= rolled) { al_draw_filled_ellipse(s.cx(), s.cy() + 4, 14, 6, rgba(90, 84, 70, 0.22f)); continue; }
        if (i == rolled - 1 && !dieRoll.landed) continue;   // 還在飛
        ta::die(s.x, s.y, s.w, rolledOrder[i].first, rolledOrder[i].second);
    }
    std::string legText = "第 " + std::to_string(game->leg) + " 段";
    al_draw_text(fc[FontRole::ButtonSmall], rgb(8, 44, 58), trayX(), trayY() + 64, ALLEGRO_ALIGN_CENTRE, legText.c_str());

    // 竹筒：擲骰時先搖（左右晃、上下跳），再往石盤一倒
    float tilt = 0, sy = shakerY() - (hov ? 4.f : 0.f);
    if (dieRoll.t < SHAKE) {
        tilt = (float)std::sin(dieRoll.t * 34) * 0.2f;
        sy -= std::fabs((float)std::sin(dieRoll.t * 17)) * 7;
    } else if (dieRoll.t < SHAKE + 0.3f) {
        tilt = 0.4f * (float)std::sin((dieRoll.t - SHAKE) / 0.3f * PI);
    }
    float glow = std::max({hov ? 0.7f : 0.f, aim ? 1.f : 0.f, tension * (0.5f + 0.5f * (float)std::sin(dc.clock * 7))});
    if (glow > 0) {
        ALLEGRO_COLOR c = aim ? rgba(196, 112, 92, 0.6f * glow) : rgba(240, 200, 110, 0.7f * glow);
        al_draw_ellipse(shakerX(), shakerY() + 2, 38, 12, c, 2);
    }
    std::vector<int> inside;   // 筒裡還有哪幾顆骰子
    for (int c = 0; c < TURTLES; ++c)
        if (!game->rolled[c]) inside.push_back(c);
    ta::shaker(shakerX(), sy, 1, tilt, inside);

    // 飛出來的骰子：大弧線落到石盤、再彈一下；落地前點數一直在變
    if (!dieRoll.landed && dieRoll.t >= SHAKE && rolled > 0) {
        float u = std::min(1.f, (dieRoll.t - SHAKE) / FLY);
        Rect s = diceSlot(rolled - 1);
        float x0 = shakerX() + 14, y0 = shakerY() - 100;
        float e = easeOut(std::min(1.f, u / 0.7f));
        float h = u < 0.7f ? std::sin(u / 0.7f * PI) * 70 : std::sin((u - 0.7f) / 0.3f * PI) * 12;
        float x = x0 + (s.x - x0) * e, y = y0 + (s.y - y0) * e - h;
        int pips = u < 0.8f ? 1 + (int)(dieRoll.t * 22) % 3 : dieRoll.pips;
        ta::die(x, y, s.w, dieRoll.color, pips);
    }
    // 落地後：骰子周圍亮一圈
    float since = dieRoll.t - SHAKE - FLY;
    if (dieRoll.landed && since < 0.6f && rolled > 0) {
        Rect s = diceSlot(rolled - 1);
        float e = since / 0.6f;
        additive();
        al_draw_ellipse(s.cx(), s.cy(), 18 + 16 * e, 18 + 16 * e, withAlpha(ta::color(dieRoll.color), 0.8f * (1 - e)), 2.5f);
        normal();
    }
}

// 單段下注：木牌掛在竹竿架上，每色一疊（5、3、2，越上面越值錢）
void TurtleScene::drawLegStacks() {
    auto& dc = DataCenter::get();
    float ry = railY(), x0 = legRect(0).x - 26, x1 = legRect(TURTLES - 1).x + legRect(TURTLES - 1).w + 26;
    // 架子：兩根木柱 + 一根竹竿
    for (float px : {x0 + 6, x1 - 6}) {
        al_draw_filled_rectangle(px - 4, ry - 6, px + 4, ry + 140, rgb(150, 108, 68));
        al_draw_line(px - 3, ry - 6, px - 3, ry + 140, rgba(255, 230, 190, 0.35f), 1);
        al_draw_filled_rounded_rectangle(px - 9, ry + 136, px + 9, ry + 146, 2, 2, rgb(112, 78, 48));
    }
    al_draw_filled_rounded_rectangle(x0, ry - 5, x1, ry + 5, 5, 5, rgb(124, 164, 74));
    al_draw_line(x0 + 4, ry - 2, x1 - 4, ry - 2, rgba(220, 240, 170, 0.6f), 1.5f);
    al_draw_line(x0 + 4, ry + 3, x1 - 4, ry + 3, rgba(40, 70, 30, 0.35f), 1.5f);
    for (float nx = x0 + 60; nx < x1 - 20; nx += 112) al_draw_line(nx, ry - 5, nx, ry + 5, rgb(70, 104, 46), 2);   // 竹節

    for (int c = 0; c < TURTLES; ++c) {
        Rect r = legRect(c);
        int n = (int)game->legStack[c].size();
        float holeY = r.y + r.w * 0.18f * 0.75f;
        if (n == 0) {   // 拿光了：只剩一個掛鉤
            al_draw_line(r.cx(), ry, r.cx(), ry + 12, rgb(120, 96, 70), 1.5f);
            al_draw_arc(r.cx() + 3, ry + 12, 3, 0, PI, rgb(120, 96, 70), 1.5f);
            continue;
        }
        bool hov = myTurn() && heldCard < 0 && !holdingTile && r.contains(dc.mouseX, dc.mouseY);
        bool aim = aiTarget >= 0 && aiChoice.kind == TurtleChoice::Leg && aiChoice.color == c;
        for (int i = n - 1; i >= 1; --i) ta::legTile({r.x + i * 3.f, r.y + i * 4.f, r.w, r.h}, c, game->legStack[c][n - 1 - i]);   // 後面還有幾張
        Rect top = {r.x, r.y - (hov ? 6.f : 0.f), r.w, r.h};
        al_draw_line(r.cx(), ry, top.cx(), holeY + top.y - r.y, rgb(120, 96, 70), 1.5f);   // 繩子
        ta::legTile(top, c, game->legStack[c].back());
        if (hov) hairline({top.x - 4, top.y - 4, top.w + 8, top.h + 8}, line(0.5f), 7);
        if (aim) {
            float p = 0.5f + 0.5f * (float)std::sin(dc.clock * 8);
            hairline({top.x - 5, top.y - 5, top.w + 10, top.h + 10}, rgba(196, 112, 92, 0.35f + 0.5f * p), 7);
        }
    }
}

// 冠軍（金荷花）與墊底（枯荷葉）：兩塊完全不同的墊子
// 卡片背面朝上、由左往右排開：看得到「誰押的、第幾張」，看不到押哪隻
void TurtleScene::drawPiles() {
    auto& dc = DataCenter::get();
    for (int w = 0; w < 2; ++w) {
        bool winner = (w == 1);
        Rect m = matRect(winner);
        ta::raceMat(m, winner);
        const auto& bets = winner ? game->winnerBets : game->loserBets;
        int n = (int)bets.size(), shownN = n;
        for (auto& f : tileFlies)
            if (f.kind == (winner ? 1 : 2)) shownN--;   // 還在飛的那張先不畫
        for (int i = 0; i < shownN; ++i) ta::cardBack(fanRect(winner, i, n), bets[i].player);
        bool target = heldCard >= 0 && myTurn();
        bool aim = aiTarget >= 0 && aiChoice.kind == TurtleChoice::Race && aiChoice.winner == winner;
        if (target || aim) {
            float p = 0.5f + 0.5f * (float)std::sin(dc.clock * 6);
            bool hov = pileAt(dc.mouseX, dc.mouseY) == w;
            ALLEGRO_COLOR c = aim ? rgba(196, 112, 92, 0.35f + 0.5f * p) : rgba(90, 140, 90, hov ? 0.95f : 0.3f + 0.3f * p);
            hairline({m.x - 5, m.y - 5, m.w + 10, m.h + 10}, c, 12);
        }
    }
}

// 電腦玩家的座位：和你面前一樣有印章、錢、手牌、拿到的木牌、荷葉，只是坐在桌子對面
void TurtleScene::drawPlayers() {
    auto& fc = FontCenter::get();
    double t = DataCenter::get().clock;
    for (int p = 1; p < game->players; ++p) {
        Rect r = panelRect(p);
        bool active = game->current == p && !game->over && phase == Phase::Play;
        ta::playerMat(r, p, active);
        if (panelPulse[p] > 0) {
            additive();
            al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 10, 10, rgba(190, 160, 108, 0.12f * panelPulse[p]));
            normal();
        }
        if (active) hairline({r.x - 4, r.y - 4, r.w + 8, r.h + 14}, withAlpha(brass(), 0.8f), 12);
        // 印章 + 錢
        ta::seal(r.x + 48, r.y + 38, 48, p, active);
        if (active && aiTarget < 0) {   // 正在想：印章旁邊冒出「…」
            float bx = r.x + 82, by = r.y + 14;
            al_draw_filled_rounded_rectangle(bx - 4, by - 11, bx + 34, by + 11, 10, 10, rgba(255, 252, 244, 0.95f));
            al_draw_filled_triangle(bx, by + 6, bx - 9, by + 15, bx + 7, by + 9, rgba(255, 252, 244, 0.95f));
            for (int i = 0; i < 3; ++i) {
                float a = 0.3f + 0.7f * (0.5f + 0.5f * (float)std::sin(t * 6 - i * 0.9));
                al_draw_filled_circle(bx + 5 + i * 10.f, by, 3, withAlpha(ta::playerColor(p), a));
            }
        }
        float cx, cy;
        coinPos(p, cx, cy);
        ta::coin(cx, cy + 3, 11);
        ta::coin(cx, cy - 2, 11);
        al_draw_text(fc[FontRole::Serif], textMain(), cx + 18, cy - 17, 0, std::to_string(game->coins[p]).c_str());
        // 手上還沒用的終局卡（背面，大家都看得到還剩幾張）
        int left = 0;
        for (int c = 0; c < TURTLES; ++c) left += !game->raceCardUsed[p][c];
        for (int i = 0; i < left; ++i) ta::cardBack(seatHandRect(p, i), p);
        // 拿到的單段下注牌
        int n = (int)game->legBets[p].size();
        for (int i = 0; i < n; ++i) {
            auto& b = game->legBets[p][i];
            bool flying = false;
            for (auto& f : tileFlies)
                if (f.kind == 0 && f.player == p && f.color == b.first && f.value == b.second) flying = true;
            if (!flying) ta::legTile(seatLegRect(p, i, n), b.first, b.second);
        }
        // 荷葉／爛泥：還在手上就放在座位右邊；放出去了就留一個淡淡的圈
        float tx, ty;
        seatTilePos(p, tx, ty);
        if (game->tilePos[p] < 0 && !tileReturning(p)) ta::spectator(tx, ty, 20, 1, -1);
        else al_draw_ellipse(tx, ty, 22, 15, withAlpha(ta::playerColor(p), 0.25f), 1.2f);
    }
}

void TurtleScene::drawMine() {
    auto& fc = FontCenter::get();
    auto& dc = DataCenter::get();
    bool mine = myTurn();
    ta::seal(70, 606, 40, 0, game->current == 0 && !game->over);
    if (panelPulse[0] > 0) {
        additive();
        al_draw_filled_circle(70, 606, 36, rgba(190, 160, 108, 0.1f * panelPulse[0]));
        normal();
    }
    ta::coin(122, 632, 9);
    al_draw_text(fc[FontRole::SerifBig], textMain(), 176, 574, ALLEGRO_ALIGN_RIGHT, std::to_string(game->coins[0]).c_str());

    // 終局下注卡：每色一張，用掉就不見
    for (int c = 0; c < TURTLES; ++c) {
        Rect r = cardRect(c);
        if (game->raceCardUsed[0][c]) { hairline(r, line(0.08f), 5); continue; }
        bool hov = mine && heldCard < 0 && !holdingTile && r.contains(dc.mouseX, dc.mouseY);
        float lift = heldCard == c ? 16.f : (hov ? 5.f : 0.f);
        Rect q = {r.x, r.y - lift, r.w, r.h};
        al_draw_filled_rounded_rectangle(q.x + 2, q.y + 4 + lift * 0.5f, q.x + q.w + 2, q.y + q.h + 4 + lift * 0.5f, 5, 5, rgba(60, 40, 20, 0.12f));
        ta::raceCard(q, c, 0);
        if (heldCard == c) hairline({q.x - 4, q.y - 4, q.w + 8, q.h + 8}, brass(), 7);
    }
    // 荷葉／爛泥（還在手上時）
    if (game->tilePos[0] < 0 && !holdingTile && !tileReturning(0)) {
        bool hov = mine && tileHomeAt(dc.mouseX, dc.mouseY);
        ta::spectator(tileHomeX(), tileHomeY() - (hov ? 4.f : 0.f), 26, tileFace, -1);
    } else if (!holdingTile) {
        al_draw_ellipse(tileHomeX(), tileHomeY(), 29, 20, line(0.12f), 1);
    }
    // 我手上的單段下注牌
    int i = 0;
    for (auto& b : game->legBets[0]) {
        bool flying = false;
        for (auto& f : tileFlies)
            if (f.kind == 0 && f.player == 0 && f.color == b.first && f.value == b.second) flying = true;
        if (!flying) ta::legTile({670 + i * 50.f, 574, 42, 54}, b.first, b.second);
        ++i;
    }
}

void TurtleScene::drawOdds() {
    if (!showOdds || !oddsReady) return;
    auto& fc = FontCenter::get();
    // 每疊下注牌下面兩條：這一段拿第一的機率、最後奪冠的機率
    for (int c = 0; c < TURTLES; ++c) {
        Rect r = legRect(c);
        float y = r.y + r.h + 18;
        float a = (float)odds.legFirst[c], b = (float)odds.raceWin[c];
        al_draw_filled_rectangle(r.x, y, r.x + r.w, y + 5, line(0.08f));
        al_draw_filled_rectangle(r.x, y, r.x + r.w * a, y + 5, ta::color(c));
        al_draw_filled_rectangle(r.x, y + 26, r.x + r.w, y + 29, line(0.08f));
        al_draw_filled_rectangle(r.x, y + 26, r.x + r.w * b, y + 29, withAlpha(ta::color(c), 0.55f));
        al_draw_text(fc[FontRole::SerifTiny], textMain(), r.x, y + 7, 0, (std::to_string((int)std::lround(a * 100)) + "%").c_str());
        al_draw_text(fc[FontRole::SerifTiny], textSub(), r.x, y + 31, 0, (std::to_string((int)std::lround(b * 100)) + "%").c_str());
    }
    Rect r0 = legRect(TURTLES - 1);
    al_draw_text(fc[FontRole::Tiny], textSub(), r0.x + r0.w + 12, r0.y + r0.h + 20, 0, "本段");
    al_draw_text(fc[FontRole::Tiny], textSub(), r0.x + r0.w + 12, r0.y + r0.h + 44, 0, "冠軍");
}

void TurtleScene::drawFlying() {
    for (auto& f : tileFlies) {
        float e = easeOut(std::min(1.f, f.t));
        if (f.kind == 0) {   // 單段下注牌飛到拿的人面前
            Rect to;
            if (f.player == 0) to = {670 + (game->legBets[0].size() - 1) * 50.f, 574, 42, 54};
            else {
                int n = (int)game->legBets[f.player].size();
                to = seatLegRect(f.player, n - 1, n);
            }
            Rect from = legRect(0);
            float ww = from.w + (to.w - from.w) * e, hh = from.h + (to.h - from.h) * e;
            ta::legTile({f.x0 + (to.x - f.x0) * e, f.y0 + (to.y - f.y0) * e - std::sin(e * PI) * 30, ww, hh}, f.color, f.value);
        } else if (f.kind == 3) {   // 一段結束：荷葉／爛泥飛回主人手上（邊飛邊縮小、翻回荷葉那面）
            float x1, y1;
            tileHome(f.player, x1, y1);
            float r = 25 + ((f.player == 0 ? 26.f : 20.f) - 25) * e;
            ta::spectator(f.x0 + (x1 - f.x0) * e, f.y0 + (y1 - f.y0) * e - std::sin(e * PI) * 50, r, e < 0.5f ? f.value : (f.player == 0 ? tileFace : 1), e < 0.5f ? f.player : -1);
        } else {             // 終局下注卡（背面朝上）飛到墊子上，排在最右邊
            bool winner = f.kind == 1;
            int n = (int)(winner ? game->winnerBets.size() : game->loserBets.size());
            Rect r = fanRect(winner, n - 1, n);
            ta::cardBack({f.x0 + (r.x - f.x0) * e, f.y0 + (r.y - f.y0) * e - std::sin(e * PI) * 40, r.w, r.h}, f.player);
        }
    }
    for (auto& c : coins) {   // 飛行中的金幣
        if (c.t < 0) continue;
        float e = easeOut(c.t);
        ta::coin(c.x0 + (c.x1 - c.x0) * e, c.y0 + (c.y1 - c.y0) * e - std::sin(c.t * PI) * 60, 8);
    }
}

void TurtleScene::drawPlay() {
    auto& dc = DataCenter::get();
    // 陰影（放在桌上的東西）
    shadow.begin();
    for (int w = 0; w < 2; ++w) {
        Rect m = matRect(w == 1);
        al_draw_filled_rounded_rectangle(m.x + 4, m.y + 10, m.x + m.w + 4, m.y + m.h + 12, 10, 10, rgb(0, 0, 0));
    }
    float x0 = legRect(0).x - 26, x1 = legRect(TURTLES - 1).x + legRect(TURTLES - 1).w + 26;
    for (float px : {x0 + 6, x1 - 6}) al_draw_filled_ellipse(px + 6, railY() + 146, 14, 5, rgb(0, 0, 0));
    for (int c = 0; c < TURTLES; ++c) {   // 掛著的木牌：影子落在下面一點
        Rect r = legRect(c);
        if (!game->legStack[c].empty()) al_draw_filled_rounded_rectangle(r.x + 10, r.y + 22, r.x + r.w + 10, r.y + r.h + 22, 5, 5, rgb(0, 0, 0));
    }
    al_draw_filled_ellipse(shakerX() + 10, shakerY() + 6, 36, 12, rgb(0, 0, 0));
    for (int p = 1; p < game->players; ++p) {   // 電腦的座位墊
        Rect r = panelRect(p);
        al_draw_filled_rounded_rectangle(r.x + 4, r.y + 12, r.x + r.w + 4, r.y + r.h + 14, 10, 10, rgb(0, 0, 0));
    }
    shadow.end(0.45f);

    drawBoard();
    drawDice();
    drawLegStacks();
    drawPiles();
    drawPlayers();
    drawMine();
    drawTurtles();
    drawOdds();
    drawPlayButtons();
    drawFlying();
    for (auto& o : fx) o->draw();

    // 拿著荷葉／爛泥：跟著滑鼠；移到能放的石頭就吸附上去
    if (holdingTile) {
        int s = spaceAt(dc.mouseX, dc.mouseY);
        if (s >= 0 && game->canPlaceTile(0, s)) {
            float x, y;
            spaceCenter(s, x, y);
            ta::spectator(x, y - 2, 25, tileFace, 0, 0.9f, forwardDir(s));
        } else {
            ta::spectator(dc.mouseX, dc.mouseY - 8, 26, tileFace, -1);
        }
    }

    // 只在需要時出現的一句說明
    if (rules->isOpen()) return;
    if (!holdingTile && heldCard < 0) {   // 任何時候都能看：墊子上有誰押了幾張、跑道上的板子是誰的
        int w = pileAt(dc.mouseX, dc.mouseY), s = spaceAt(dc.mouseX, dc.mouseY);
        if (w >= 0) {
            const auto& bets = w == 1 ? game->winnerBets : game->loserBets;
            std::string tip = std::string(w == 1 ? "冠軍" : "墊底") + "：";
            if (bets.empty()) tip += "還沒有人押";
            else {
                tip += std::to_string(bets.size()) + " 張，";
                for (size_t i = 0; i < bets.size(); ++i) tip += (i ? " → " : "") + playerSeal(bets[i].player);
                tip += "（越前面越早押）";
            }
            tooltip(tip);
        } else if (s >= 0 && shown.tile[s] != 0) {
            int o = shown.tileOwner[s];
            tooltip((o == 0 ? std::string("你") : playerSeal(o)) + "的" + (shown.tile[s] > 0 ? "荷葉：往前跳一格" : "爛泥：滑回一格") + " · 固定到這一段結束才收回");
        }
    }
    if (!myTurn()) return;
    if (holdingTile) tooltip(tileFace > 0 ? "荷葉：踩到的烏龜再往前跳一格 · 右鍵翻面" : "爛泥：踩到的烏龜滑回一格 · 右鍵翻面");
    else if (heldCard >= 0) tooltip(pileAt(dc.mouseX, dc.mouseY) == 1 ? "押牠最後拿冠軍" : pileAt(dc.mouseX, dc.mouseY) == 0 ? "押牠最後墊底" : "放到「冠軍」或「墊底」");
    else if (shakerAt(dc.mouseX, dc.mouseY)) tooltip("擲骰 +1 元");
    else if (legAt(dc.mouseX, dc.mouseY) >= 0 && game->canTakeLeg(legAt(dc.mouseX, dc.mouseY))) {
        int c = legAt(dc.mouseX, dc.mouseY);
        tooltip(std::string("押") + turtleName(c) + "這一段領先");
    } else if (cardAt(dc.mouseX, dc.mouseY) >= 0 && game->canRaceBet(0, cardAt(dc.mouseX, dc.mouseY))) tooltip("押終局的冠軍或墊底");
    else if (tileHomeAt(dc.mouseX, dc.mouseY) && game->tilePos[0] < 0) tooltip("荷葉／爛泥：放在沒有烏龜的石頭上，有人踩到你拿 1 元 · 放了就不能動，這一段結束才收回");
}

// 最後一顆骰子：畫面四周慢慢暗下來（四條由外往內變透明的邊）
void TurtleScene::drawFlat() {
    if (tension < 0.02f) return;
    const float W = DataCenter::W, H = DataCenter::H, in = 190;
    ALLEGRO_COLOR o = rgba(24, 16, 10, 0.42f * tension), z = rgba(24, 16, 10, 0);
    const float q[4][8] = {{0, 0, W, 0, W - in, in, in, in},
                           {W, 0, W, H, W - in, H - in, W - in, in},
                           {W, H, 0, H, in, H - in, W - in, H - in},
                           {0, H, 0, 0, in, in, in, H - in}};
    for (auto& p : q) {
        ALLEGRO_VERTEX v[4] = {{p[0], p[1], 0, 0, 0, o}, {p[2], p[3], 0, 0, 0, o}, {p[4], p[5], 0, 0, 0, z}, {p[6], p[7], 0, 0, 0, z}};
        al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_FAN);
    }
}

// ----- 開始畫面與計分 -----
void TurtleScene::drawLogo(float x, float y, float size) { ta::mark(x, y, size, GREEN()); }

void TurtleScene::drawSetupArt() {
    double t = DataCenter::get().clock;
    // 像產品照：一段池塘跑道、一疊嵌在一起的烏龜、竹筒、骰子、掛著的木牌
    shadow.begin();
    al_draw_filled_ellipse(1150, 238, 34, 11, rgb(0, 0, 0));
    for (int i = 0; i < 3; ++i) al_draw_filled_rounded_rectangle(726 + i * 100.f, 560, 810 + i * 100.f, 668, 5, 5, rgb(0, 0, 0));
    shadow.end(0.5f);

    drawRipples();
    for (int i = 0; i < 4; ++i) ta::stone(752 + i * 124.f, 384, 92, 74, i * 37 + 11);
    ta::spectator(1000, 382, 30, 1, -1);
    float s = 2.0f, feet = 404;
    float bob = 3 * (float)std::sin(t * 1.6);
    // 一疊 2 隻（騎在一起）＋ 正要跳上去的第 3 隻；五隻顏色各出現一次
    ta::turtleStack(876, feet, s, {1, 2}, false);
    ta::turtle(876, feet - 2 * ta::stackStep(s) - 10 + bob, s, 4, false);
    ta::turtle(752, feet, s, 0, false);
    ta::turtle(1124, feet, s, 3, false);
    ta::shaker(1146, 232, 1.05f, 0.06f * (float)std::sin(t * 2.2), {0, 2, 4});
    ta::die(1054, 206, 34, 2, 3);
    ta::die(1184, 254, 30, 4, 1);
    // 掛著的木牌
    al_draw_filled_rounded_rectangle(706, 524, 1030, 534, 5, 5, rgb(124, 164, 74));
    al_draw_line(710, 527, 1026, 527, rgba(220, 240, 170, 0.6f), 1.5f);
    const int col[3] = {0, 3, 1}, val[3] = {5, 3, 2};
    for (int i = 0; i < 3; ++i) {
        Rect r = {722 + i * 100.f, 548, 84, 108};
        al_draw_line(r.cx(), 529, r.cx(), r.y + 11, rgb(120, 96, 70), 1.5f);
        ta::legTile(r, col[i], val[i]);
    }
}

void TurtleScene::fillScoreSheet(ScoreSheet& s) {
    std::vector<int> order;
    for (int p = 0; p < game->players; ++p) order.push_back(p);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) { return game->coins[a] > game->coins[b]; });
    int w = game->winnerIndex();
    s.win = (w == 0);
    s.headline = s.win ? "勝利" : playerName(w) + " 獲勝";
    for (int p : order) s.rows.push_back({playerName(p), std::to_string(game->coins[p]) + " 元", p == 0 ? ink() : textSub(), p == 0});
    int rank[TURTLES];
    game->board.ranking(rank);
    s.note = std::string(turtleName(rank[0])) + "奪冠 · " + turtleName(rank[TURTLES - 1]) + "墊底";
}

std::unique_ptr<Scene> createTurtleScene() {
    SoundCenter::get().music(SoundFX::PondMusic);
    return std::make_unique<TurtleScene>();
}
