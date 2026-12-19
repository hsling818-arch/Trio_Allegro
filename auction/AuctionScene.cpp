#include "AuctionScene.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/SoundCenter.h"
#include "AuctionArt.h"
#include "AuctionRuleBook.h"

using namespace gfx;
using namespace tableart;
namespace au = auctionart;

namespace {
const float PI = 3.14159265f;
const float CARD_W = 120, CARD_H = 168;     // 拍賣台上的房產卡
const float CHQ_W = 150, CHQ_H = 80;        // 支票

const char* SEAL[AUCTION_MAX] = {"你", "1", "2", "3", "4", "5"};
const char* NAME[AUCTION_MAX] = {"你", "對手 1", "對手 2", "對手 3", "對手 4", "對手 5"};
ALLEGRO_COLOR playerColor(int p) {
    static const int c[AUCTION_MAX][3] = {{58, 52, 60}, {26, 122, 124}, {176, 70, 96}, {96, 108, 132}, {176, 120, 40}, {104, 140, 70}};
    return rgb(c[p][0], c[p][1], c[p][2]);
}
std::string wan(int n) { return std::to_string(n) + " 萬"; }

// 直接寫在拍賣廳背景上的字（綠絨布、木頭）：米白字 + 深色影子，才看得清楚
void label(float px, float x, float y, int flags, const std::string& s) {
    au::text(px, true, rgba(30, 20, 10, 0.75f), x + 1.5f, y + 2, flags, s);
    au::text(px, true, rgb(250, 242, 222), x, y, flags, s);
}
}  // namespace

// ----- 建構 -----
AuctionScene::AuctionScene()
    : TabletopScene(std::make_unique<AuctionRuleBook>(),
                    {"PROPERTY  AUCTION", "房產拍賣會", "先喊價買房子，再把房子賣成支票 · 錢最多的人贏", rgb(126, 34, 48)},
                    {{"對手", {"2 人", "3 人", "4 人", "5 人"}, {}, &opponents},
                     {"難度",
                      {"簡單", "普通", "困難"},
                      {"電腦常常亂喊價、隨便賣", "電腦會算這輪值不值得搶", "電腦會留錢，也會算別人可能出哪張"},
                      &difficulty}}) {}

std::string AuctionScene::playerName(int p) const { return NAME[p]; }

// ----- 流程 -----
void AuctionScene::newGame() {
    auto& dc = DataCenter::get();
    unsigned seed = dc.argSeed ? (unsigned)dc.argSeed : std::random_device{}();
    game = std::make_unique<AuctionGame>(opponents + 3, seed);
    aiRng.seed(seed * 13 + 5);
    flies.clear();
    reveals.clear();
    revealing = false;
    for (int p = 0; p < AUCTION_MAX; ++p) {
        hiddenDeeds[p].clear();
        freshDeeds[p].clear();
        hiddenCheques[p] = 0;
    }
    bubbleT.assign(AUCTION_MAX, 0);
    showRow();
    queue(1.0f, {});
    queue(0, [this] { startTurn(); });
}

// 自動展示：用困難電腦的想法代替玩家
void AuctionScene::autoMove() {
    if (game->stage == AuctionGame::Buying) doBid(planAuctionBid(*game, 0, 2, aiRng));
    else doSell(0, planAuctionSale(*game, 0, 2, aiRng).deed);
}

bool AuctionScene::myTurn() const {
    if (phase != Phase::Play || !game || game->over() || busy() || revealing) return false;
    if (game->stage == AuctionGame::Buying) return game->current == 0;
    return game->p[0].selling < 0;
}

// 拍賣台換成規則裡「這一輪」的卡，一張一張浮現
void AuctionScene::showRow() {
    selling = game->stage != AuctionGame::Buying;
    row = game->table;
    rowAppear.assign(row.size(), 0);
    for (size_t i = 0; i < row.size(); ++i) rowAppear[i] = -0.12f * i;
    SoundCenter::get().play(SoundFX::Deal);
}

void AuctionScene::startTurn() {
    if (!game || game->over()) return;
    if (game->stage == AuctionGame::Buying) {
        int p = game->current;
        if (p == 0) {
            typed.clear();
            SoundCenter::get().play(SoundFX::Turn, 0.7f);
            return;
        }
        queue(0.55f, {});
        queue(0, [this, p] { doBid(planAuctionBid(*game, p, difficulty, aiRng)); });
        return;
    }
    // 下半場：電腦一個一個（蓋著）選好，最後等你出
    for (int p = 1; p < game->players; ++p) {
        if (game->p[p].selling >= 0) continue;
        queue(0.3f, [this, p] { doSell(p, planAuctionSale(*game, p, difficulty, aiRng).deed); });
    }
    queue(0, [this] {
        SoundCenter::get().play(SoundFX::Turn, 0.7f);
    });
}

void AuctionScene::fly(Fly::Kind k, int value, Rect from, Rect to, float delay, std::function<void()> land) {
    flies.push_back({k, value, from.x, from.y, from.w, to.x, to.y, to.w, -delay, std::move(land)});
}

// 喊價或不跟（你和電腦都走這裡）：AuctionChoice → AuctionAction → AuctionGame::perform()（多型）
void AuctionScene::doBid(const AuctionChoice& c) {
    int p = game->current;
    auto action = c.makeAction(p);
    if (!game->perform(*action)) {
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    if (c.kind == AuctionChoice::Raise) {
        bubbleT[p] = 0;   // 號碼牌彈一下
        auctioneer(wan(c.amount) + "！");
        SoundCenter::get().play(SoundFX::Click, 0.7f, 1.0f + 0.03f * std::min(10, c.amount));
        queue(0.5f, {});
        queue(0, [this] { startTurn(); });
        return;
    }
    float wait = 0;

    animateTakes(wait);
    if (game->roundEnded) {
        afterRoundEnd(wait);
        return;
    }
    queue(wait, {});
    queue(0, [this] { startTurn(); });
}

// 剛剛被拿走的房子：從拍賣台飛到那個人面前
void AuctionScene::animateTakes(float& wait) {
    int k = 0;
    for (auto& t : game->lastTakes) {
        int slot = -1;
        for (int i = 0; i < (int)row.size(); ++i)
            if (row[i] == t.deed) slot = i;
        if (slot < 0) continue;
        row[slot] = -1;
        const auto& deeds = game->p[t.player].deeds;
        int idx = (int)(std::find(deeds.begin(), deeds.end(), t.deed) - deeds.begin());
        // 對手：剛拿的排在蓋著的手牌後面（最後一格）
        Rect to = t.player == 0 ? handRect(idx) : miniDeedRect(t.player, (int)deeds.size() - 1);
        hiddenDeeds[t.player].push_back(t.deed);
        freshDeeds[t.player].push_back(t.deed);
        int p = t.player, d = t.deed, refund = t.refund, paid = t.paid;
        bool last = game->roundEnded && k == (int)game->lastTakes.size() - 1;
        fly(Fly::Deed, d, rowRect(slot), to, k * 0.45f, [this, p, d, refund, paid, last, to] {
            auto& h = hiddenDeeds[p];
            auto it = std::find(h.begin(), h.end(), d);
            if (it != h.end()) h.erase(it);
            SoundCenter::get().play(last ? SoundFX::Match : SoundFX::Snap, 0.7f);
            ALLEGRO_FONT* f = au::font(22, true);
            float sx, sy;
            sealPos(p, sx, sy);
            if (refund > 0) fx.push_back(std::make_unique<FloatingText>(sx + 40, sy - 10, "退 " + wan(refund), brass(), f));
            if (last && paid > 0) fx.push_back(std::make_unique<FloatingText>(sx + 40, sy - 10, "付 " + wan(paid), warn(), f));
            spawnSparks(fx, to.cx(), to.cy(), last ? 12 : 5, au::tierColor(d));
        });
        ++k;
    }
    SoundCenter::get().play(SoundFX::Flip, 0.8f);
    wait = 0.7f + 0.45f * std::max(0, k - 1);
}

// 這一輪拍完了：落槌 → 翻下一輪（或進入下半場）
void AuctionScene::afterRoundEnd(float wait) {
    queue(wait, {});
    queue(1.4f, [this] {
        gavelT = 0;
        auctioneer("成交！");
        SoundCenter::get().play(SoundFX::Snap, 1.0f, 0.8f);
    });
    if (game->stage == AuctionGame::Selling) {
        queue(1.8f, [this] {
            showBanner("下半場：賣房", 1.6f);
            SoundCenter::get().play(SoundFX::Trio);
        });
    }
    queue(0, [this] {
        for (auto& f : freshDeeds) f.clear();   // 新的一輪：對手買到的房子收進手牌（蓋起來）
        SoundCenter::get().play(SoundFX::Flip, 0.4f);
        showRow();
    });
    queue(0.6f, {});
    queue(0, [this] { startTurn(); });
}

// 賣房：出一張（蓋著）；最後一個人出完，規則就會翻牌結算
void AuctionScene::doSell(int p, int deed) {
    const auto& before = game->p[p].deeds;
    int handIdx = (int)(std::find(before.begin(), before.end(), deed) - before.begin());
    SellAction a(p, deed);
    if (!game->perform(a)) {
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    if (p != 0) SoundCenter::get().play(SoundFX::Flip, 0.5f);
    if (game->lastSales.empty()) return;

    // ---- 翻牌：每張房子飛到它換到的支票下面 ----
    revealing = true;
    reveals.clear();
    std::vector<Reveal> rs;
    for (int k = 0; k < (int)game->lastSales.size(); ++k) {
        auto& s = game->lastSales[k];
        rs.push_back({s.player, s.deed, s.cheque, game->players - 1 - k});
        hiddenCheques[s.player]++;
    }
    for (auto& r : rs) {
        Rect from = r.player == 0 ? handRect(handIdx) : Rect{seatRect(r.player).cx() - 20, seatRect(r.player).y + 30, 40, 56};
        fly(Fly::Deed, r.deed, from, revealRect(r.slot), 0.05f * r.slot);
    }
    SoundCenter::get().play(SoundFX::Flip);
    int mine = 0;
    for (auto& r : rs)
        if (r.player == 0) mine = r.cheque;
    queue(0.7f, [this, rs] { reveals = rs; });
    queue(1.8f, [this, mine] {
        fx.push_back(std::make_unique<FloatingText>(1150, 520, "+" + wan(mine), mine > 0 ? brass() : warn(), au::font(30, true)));
        SoundCenter::get().play(mine >= 10 ? SoundFX::Match : mine == 0 ? SoundFX::Fail : SoundFX::Snap, 0.8f);
    });
    queue(1.0f, [this, rs] {   // 支票飛給每個人
        int k = 0;
        for (auto& r : rs) {
            row[r.slot] = -1;
            int p = r.player, n = (int)game->p[p].cheques.size() - hiddenCheques[p];
            Rect to = chequePile(p, n);
            fly(Fly::Cheque, r.cheque, rowRect(r.slot), to, k * 0.08f, [this, p] {
                hiddenCheques[p]--;
                SoundCenter::get().play(SoundFX::Deal, 0.5f);
            });
            ++k;
        }
        reveals.clear();
    });
    queue(0, [this] {
        revealing = false;
        if (!game->over()) {
            showRow();
            queue(0.5f, {});
            queue(0, [this] { startTurn(); });
        }
    });
}

// ----- 版面 -----
Rect AuctionScene::seatRect(int p) const {
    int n = game ? game->players - 1 : 2;
    float w = (1240 - (n - 1) * 12.f) / n;
    return {20 + (p - 1) * (w + 12), 10, w, 124};
}
void AuctionScene::sealPos(int p, float& x, float& y) const {
    if (p == 0) { x = 62; y = 470; return; }
    Rect s = seatRect(p);
    x = s.x + 38;
    y = s.y + 38;
}
Rect AuctionScene::miniDeedRect(int p, int i) const {
    Rect s = seatRect(p);
    int n = std::max(1, (int)game->p[p].deeds.size());
    float step = std::min(46.f, (s.w - 78 - 84) / n);   // 房子多、座位窄時疊在一起
    return {s.x + 78 + i * step, s.y + s.h - 64, 42, 58};
}
Rect AuctionScene::handRect(int i) const { return {178 + i * 92.f, 522, 84, 118}; }
Rect AuctionScene::rowRect(int i) const {
    int n = (int)row.size();
    if (selling) {
        float total = n * CHQ_W + (n - 1) * 14;
        return {640 - total / 2 + i * (CHQ_W + 14), 176, CHQ_W, CHQ_H};
    }
    float total = n * CARD_W + (n - 1) * 16;
    return {640 - total / 2 + i * (CARD_W + 16), 160, CARD_W, CARD_H};
}
Rect AuctionScene::revealRect(int i) const {
    Rect c = rowRect(i);
    return {c.cx() - 40, 270, 80, 112};
}
Rect AuctionScene::chequePile(int p, int i) const {
    if (p == 0) return {936, 478 + i * 14.f, CHQ_W, CHQ_H};
    Rect s = seatRect(p);
    return {s.x + s.w - 58, s.y + 10 + std::min(i, 4) * 2.f, 46, 25};
}

int AuctionScene::handAt(float x, float y) const {
    const auto& d = game->p[0].deeds;
    for (int i = (int)d.size() - 1; i >= 0; --i)
        if (handRect(i).contains(x, y)) return i;
    return -1;
}
int AuctionScene::rowAt(float x, float y) const {
    for (int i = 0; i < (int)row.size(); ++i)
        if (row[i] >= 0 && rowRect(i).contains(x, y)) return i;
    return -1;
}

// ----- 更新與輸入 -----
void AuctionScene::updateTable(float dt) {
    float k = dt;
    std::vector<std::function<void()>> landed;
    for (auto& f : flies) {
        float dur = f.kind == Fly::Coin ? 0.35f : 0.55f;
        f.t += k / dur;
        if (f.t >= 1 && f.land) {
            landed.push_back(f.land);
            f.land = nullptr;
        }
    }
    flies.erase(std::remove_if(flies.begin(), flies.end(), [](const Fly& f) { return f.t >= 1; }), flies.end());
    for (auto& fn : landed) fn();
    for (auto& a : rowAppear) a += k;
    for (auto& b : bubbleT) b += dt;
    callT += dt;
    shakeT += dt;
    gavelT += dt;
    for (int p = 0; p < game->players; ++p) {   // 號碼牌：有喊價、還沒退出 → 舉著
        const AuctionPlayer& pl = game->p[p];
        float target = (!selling && game->stage == AuctionGame::Buying && !pl.out && pl.bid > 0) ? 1.f : 0.f;
        paddleT[p] += (target - paddleT[p]) * (1 - std::exp(-dt * 10));
    }
}

void AuctionScene::onPlayMouseDown(float x, float y, int button) {
    if (!game || button != 1 || !myTurn()) return;
    if (game->stage == AuctionGame::Selling) {
        int i = handAt(x, y);
        if (i >= 0) doSell(0, game->p[0].deeds[i]);
        return;
    }
    // 不跟：直接點拍賣台上的房子或牌堆
    if (rowAt(x, y) >= 0 || deckRect().contains(x, y)) {
        AuctionChoice c;
        c.kind = AuctionChoice::Fold;
        typed.clear();
        doBid(c);
        return;
    }
    if (paddleRect().contains(x, y)) submitBid();   // 點自己的號碼牌 = 喊出打的價錢
}

// 喊價：用鍵盤打數字，Enter（或點號碼牌）喊出去
void AuctionScene::submitBid() {
    int amount = typed.empty() ? 0 : std::stoi(typed);
    if (!game->canRaise(0, amount)) {   // 太低或錢不夠：號碼牌抖一下
        shakeT = 0;
        SoundCenter::get().play(SoundFX::Fail, 0.5f);
        return;
    }
    AuctionChoice c;
    c.kind = AuctionChoice::Raise;
    c.amount = amount;
    typed.clear();
    doBid(c);
}

void AuctionScene::onPlayKey(int k) {
    if (!game || !myTurn() || game->stage != AuctionGame::Buying) return;
    int digit = -1;
    if (k >= ALLEGRO_KEY_0 && k <= ALLEGRO_KEY_9) digit = k - ALLEGRO_KEY_0;
    if (k >= ALLEGRO_KEY_PAD_0 && k <= ALLEGRO_KEY_PAD_9) digit = k - ALLEGRO_KEY_PAD_0;
    if (digit >= 0 && typed.size() < 2 && !(typed.empty() && digit == 0)) {
        typed += char('0' + digit);
        SoundCenter::get().play(SoundFX::Click, 0.4f, 1.0f + 0.05f * digit);
    }
    if (k == ALLEGRO_KEY_BACKSPACE && !typed.empty()) typed.pop_back();
    if (k == ALLEGRO_KEY_ENTER || k == ALLEGRO_KEY_PAD_ENTER) submitBid();
}

// ----- 繪圖 -----
void AuctionScene::drawSeal(float x, float y, float r, int p, bool active) {
    al_draw_filled_circle(x + 1.5f, y + 2.5f, r, rgba(40, 24, 10, 0.18f));
    al_draw_filled_circle(x, y, r, playerColor(p));
    al_draw_circle(x, y, r * 0.84f, rgba(255, 246, 226, 0.55f), 1.2f);
    au::text(r * 0.85f, true, rgb(255, 248, 232), x, y, ALLEGRO_ALIGN_CENTRE, SEAL[p]);
    if (active) al_draw_circle(x, y, r + 4, withAlpha(brass(), 0.9f), 2);
}

// 電腦的座位墊：印章、金幣、正在喊多少、買到的房子、拿到幾張支票
void AuctionScene::drawSeats() {
    bool buying = game->stage == AuctionGame::Buying;
    for (int p = 1; p < game->players; ++p) {
        Rect r = seatRect(p);
        const AuctionPlayer& pl = game->p[p];
        al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 10, 10, rgb(253, 247, 233));
        al_draw_filled_rounded_rectangle(r.x, r.y, r.x + 6, r.y + r.h, 3, 3, playerColor(p));
        hairline(r, line(0.7f), 10);
        float sx, sy;
        sealPos(p, sx, sy);
        drawSeal(sx, sy, 22, p, false);
        au::text(17, true, textMain(), sx, sy + 40, ALLEGRO_ALIGN_CENTRE, std::to_string(pl.coins) + " 萬");
        if (buying && !selling) {   // 號碼牌：喊價時舉起來（寫著喊的錢），不跟時放下
            float u = paddleT[p], bounce = std::max(0.f, 1 - bubbleT[p] * 4) * std::sin(bubbleT[p] * 30) * 0.08f;
            float px = r.x + r.w - 46, py = r.y + r.h - 6 + (1 - u) * 34;
            bool top = game->highBidder() == p;
            if (u > 0.05f) {
                au::paddle(px, py, 0.72f, pl.bid, -0.08f + bounce, u);
                if (top) {   // 目前最高：牌面外一圈金色
                    float fx, fy, fr;
                    au::paddleFace(px, py, 0.72f, -0.08f + bounce, fx, fy, fr);
                    al_draw_circle(fx, fy, fr + 4, withAlpha(brass(), u), 2.5f);
                }
            }
        }
        // 下半場：蓋著的那張
        if (!buying && pl.selling >= 0 && !revealing) au::deedBack({r.x + r.w - 100, r.y + 40, 34, 48});
        // 買到的房子：之前買的收在手牌裡（蓋著，只看得到幾張）；這一輪剛拿的排在最後、先翻開
        int i = 0;
        for (int d : pl.deeds)
            if (!isFresh(p, d)) au::deedBack(miniDeedRect(p, i++));
        for (int d : pl.deeds) {
            if (!isFresh(p, d)) continue;
            Rect q = miniDeedRect(p, i++);
            if (std::find(hiddenDeeds[p].begin(), hiddenDeeds[p].end(), d) == hiddenDeeds[p].end()) au::deedMini(q, d);
        }
    }
}

// 拍賣台：牌堆、這一輪的卡、翻牌時的房子、右邊的輪數
void AuctionScene::drawRow() {
    auto& dc = DataCenter::get();
    // 牌堆
    Rect d = deckRect();
    int left = selling ? (int)game->chequeDeck.size() : (int)game->deedDeck.size();
    if (left > 0) {
        for (int i = std::min(5, left / game->players); i >= 0; --i) {
            Rect q = {d.x + i * 1.5f, d.y - i * 2.f, d.w, d.h};
            if (selling) au::chequeBack({q.x - 20, q.y + 30, CHQ_W * 0.9f, CHQ_H * 0.9f});
            else au::deedBack(q);
        }
    } else {
        hairline(d, line(0.12f), 6);
    }

    // 這一輪的卡
    int lowest = -1;
    for (int i = 0; i < (int)row.size(); ++i)
        if (row[i] >= 0) { lowest = i; break; }
    bool mine = myTurn() && !selling;
    for (int i = 0; i < (int)row.size(); ++i) {
        Rect r = rowRect(i);
        if (row[i] < 0) { hairline(r, line(0.12f), 6); continue; }
        float a = clampf(rowAppear[i] / 0.3f, 0, 1);
        if (a <= 0) { hairline(r, line(0.12f), 6); continue; }
        Rect q = {r.x, r.y - (1 - a) * 12, r.w, r.h};
        if (selling) au::cheque(q, row[i], a);
        else au::deed(q, row[i], a);
        if (mine && i == lowest) {   // 你不跟的話拿這張
            hairline({q.x - 4, q.y - 4, q.w + 8, q.h + 8}, withAlpha(brass(), 0.5f + 0.3f * (float)std::sin(dc.clock * 4)), 9);
        }
    }
    // 翻牌：房子擺在換到的支票下面，下面是誰的印章
    for (auto& r : reveals) {
        Rect q = revealRect(r.slot);
        al_draw_filled_rounded_rectangle(q.x + 2, q.y + 4, q.x + q.w + 2, q.y + q.h + 4, 6, 6, rgba(60, 40, 20, 0.15f));
        au::deed(q, r.deed);
        drawSeal(q.cx(), q.y + q.h + 18, 15, r.player, r.player == 0);
    }
    // 右邊：上半場／下半場、第幾輪、目前最高
    float rx = 1250;
    std::string rd = std::to_string(game->over() ? game->rounds : game->round) + " / " + std::to_string(game->rounds);
    button({rx - 84, 160, 84, 36}, "第 " + rd, false, false, true, true);   // 小牌子：在花花的背景上才看得清楚
    drawLectern();
}

// 講台：拍賣槌（成交時敲下去）+ 拍賣官喊的話
void AuctionScene::drawLectern() {
    float x = lecternX(), y = 420, s = 0.8f;
    au::lectern(x, y, s);
    // 槌子：平常斜放在槌座上；落槌時舉起來再敲下去
    float t = gavelT, lift = 0;
    if (t < 0.18f) lift = t / 0.18f;
    else if (t < 0.26f) lift = 1 - (t - 0.18f) / 0.08f;
    float top = y - au::lecternHeight(s);   // 檯面的高度
    float hx = x + 20, hy = top - 15 - lift * 34;   // 槌子橫躺在檯面上（槌頭朝右）
    au::gavel(hx, hy, 0.9f, 1.5f - lift * 0.9f);
    if (t >= 0.26f && t < 0.6f) {   // 敲下去的那一下：一圈震動
        float k = (t - 0.26f) / 0.34f;
        al_draw_ellipse(hx + 10, top, 18 + k * 30, 6 + k * 10, rgba(120, 80, 40, 0.5f * (1 - k)), 2);
    }
    // 拍賣官喊的話：講台上方的對話框
    if (!call.empty() && callT < 2.6f) {
        float a = std::min({1.f, callT / 0.15f, (2.6f - callT) / 0.4f});
        ALLEGRO_FONT* f = au::font(22, true);
        float w = al_get_text_width(f, call.c_str()) + 28, bx = std::min(1268 - w, x - w / 2), by = top - 70;
        al_draw_filled_rounded_rectangle(bx, by, bx + w, by + 40, 10, 10, rgba(252, 246, 230, 0.97f * a));
        al_draw_rounded_rectangle(bx, by, bx + w, by + 40, 10, 10, rgba(92, 64, 40, 0.8f * a), 1.4f);
        al_draw_filled_triangle(x - 8, by + 40, x + 8, by + 40, x, by + 52, rgba(252, 246, 230, 0.97f * a));
        au::text(22, true, rgba(70, 48, 30, a), bx + w / 2, by + 20, ALLEGRO_ALIGN_CENTRE, call);
    }
}

// 你：印章、金幣、喊的錢、手上的房子、拿到的支票
void AuctionScene::drawMine() {
    auto& dc = DataCenter::get();
    const AuctionPlayer& me = game->p[0];
    bool buying = game->stage == AuctionGame::Buying && !selling;
    bool turn = buying ? game->current == 0 && !game->over() : myTurn();
    drawSeal(62, 470, 26, 0, turn);
    // 金幣
    int n = me.coins;
    if (n > 0) {
        al_draw_filled_ellipse(64, 590, 22, 13, rgba(40, 24, 10, 0.16f));
        au::coin(62, 590, 20, std::min(6, std::max(1, n / 3)));
    }
    label(24, 62, 622, ALLEGRO_ALIGN_CENTRE, wan(n));
    // 喊的錢
    if (buying && myTurn()) {   // 輪到我：號碼牌拿在手上，打的數字直接寫在上面（還沒打 = 淡淡的最低價）
        float shake = shakeT < 0.4f ? std::sin(shakeT * 50) * (0.4f - shakeT) * 0.4f : 0;
        bool none = typed.empty();
        int shown = none ? game->minRaise() : std::stoi(typed);
        au::paddle(128, 540, 0.95f, shown, 0.1f + shake, 1, none);
        float glow = 0.5f + 0.4f * (float)std::sin(dc.clock * 4), fx, fy, fr;
        au::paddleFace(128, 540, 0.95f, 0.1f + shake, fx, fy, fr);
        al_draw_circle(fx, fy, fr + 5, withAlpha(brass(), glow), 2.5f);
    } else if (buying && paddleT[0] > 0.05f) {   // 喊過價：號碼牌舉著
        float u = paddleT[0], bounce = std::max(0.f, 1 - bubbleT[0] * 4) * std::sin(bubbleT[0] * 30) * 0.08f;
        au::paddle(128, 540 + (1 - u) * 40, 0.95f, me.bid, 0.1f + bounce, u);
    }
    // 手上的房子
    bool pick = myTurn() && game->stage == AuctionGame::Selling;
    int hov = pick ? handAt(dc.mouseX, dc.mouseY) : -1;
    if (me.deeds.empty()) {
        hairline(handRect(0), line(0.12f), 6);
    }
    for (int i = 0; i < (int)me.deeds.size(); ++i) {
        int d = me.deeds[i];
        if (std::find(hiddenDeeds[0].begin(), hiddenDeeds[0].end(), d) != hiddenDeeds[0].end()) continue;
        Rect r = handRect(i);
        float lift = i == hov ? 14.f : pick ? 4.f : 0.f;
        Rect q = {r.x, r.y - lift, r.w, r.h};
        al_draw_filled_rounded_rectangle(q.x + 2, q.y + 4, q.x + q.w + 2, q.y + q.h + 4, 6, 6, rgba(60, 40, 20, 0.14f));
        au::deed(q, d);
        if (pick) hairline({q.x - 3, q.y - 3, q.w + 6, q.h + 6}, withAlpha(brass(), i == hov ? 1.f : 0.45f), 8);
    }
    // 拿到的支票
    int nc = (int)me.cheques.size() - hiddenCheques[0];
    int sum = 0;
    for (int i = 0; i < nc; ++i) sum += me.cheques[i];
    if (nc > 0 || game->stage != AuctionGame::Buying) {
        if (nc > 0) label(22, 936, 458, 0, wan(sum));
        for (int i = 0; i < nc; ++i) au::cheque(chequePile(0, i), me.cheques[i]);
        if (nc == 0) hairline(chequePile(0, 0), line(0.12f), 4);
    }
}

void AuctionScene::drawFlies() {
    for (auto& f : flies) {
        if (f.t < 0) continue;
        float e = easeOut(std::min(1.f, f.t));
        float x = f.x0 + (f.x1 - f.x0) * e, y = f.y0 + (f.y1 - f.y0) * e, w = f.w0 + (f.w1 - f.w0) * e;
        float arc = std::sin(e * PI) * 40;
        switch (f.kind) {
        case Fly::Deed: au::deed({x, y - arc, w, w * 1.4f}, f.value); break;
        case Fly::DeedBack: au::deedBack({x, y - arc, w, w * 1.4f}); break;
        case Fly::Cheque: au::cheque({x, y - arc, w, w * CHQ_H / CHQ_W}, f.value); break;
        case Fly::Coin: au::coin(x + w / 2, y - arc * 0.6f, 11, 1); break;
        }
    }
}

void AuctionScene::drawPlay() {
    shadow.begin();
    for (int p = 1; p < game->players; ++p) {
        Rect r = seatRect(p);
        al_draw_filled_rounded_rectangle(r.x + 4, r.y + 10, r.x + r.w + 4, r.y + r.h + 12, 10, 10, rgb(0, 0, 0));
    }
    for (int i = 0; i < (int)row.size(); ++i) {
        if (row[i] < 0) continue;
        Rect r = rowRect(i);
        al_draw_filled_rounded_rectangle(r.x + 3, r.y + 6, r.x + r.w + 3, r.y + r.h + 8, 6, 6, rgb(0, 0, 0));
    }
    Rect d = deckRect();
    if (!selling) al_draw_filled_rounded_rectangle(d.x + 3, d.y + 6, d.x + d.w + 3, d.y + d.h + 8, 6, 6, rgb(0, 0, 0));
    shadow.end(0.4f);

    drawSeats();
    drawRow();
    drawMine();
    drawPlayButtons();
    drawFlies();
    for (auto& o : fx) o->draw();
}

// ----- 開始畫面與計分 -----
void AuctionScene::drawBackground() {
    au::background();
}

void AuctionScene::drawLogo(float x, float y, float size) { au::mark(x + size / 2, y + size * 0.2f, size); }

void AuctionScene::drawSetupArt() {
    // 三張由破到豪華的房子攤開、一張支票、一疊金幣和拍賣槌
    shadow.begin();
    for (int i = 0; i < 3; ++i) al_draw_filled_rounded_rectangle(700 + i * 150.f, 186, 836 + i * 150.f, 380, 8, 8, rgb(0, 0, 0));
    al_draw_filled_rounded_rectangle(730, 432, 920, 538, 6, 6, rgb(0, 0, 0));
    shadow.end(0.45f);
    const int show[3] = {3, 16, 29};
    for (int i = 0; i < 3; ++i) au::deed({696 + i * 150.f, 176 - (i == 1 ? 10.f : 0.f), 136, 190}, show[i]);
    au::cheque({726, 424, 190, 102}, 15);
    al_draw_filled_ellipse(1010, 520, 30, 16, rgba(40, 24, 10, 0.18f));
    au::coin(1006, 516, 28, 6);
    au::gavel(1130, 480, 1.6f, -0.5f);
}

void AuctionScene::fillScoreSheet(ScoreSheet& s) {
    std::vector<int> order;
    for (int p = 0; p < game->players; ++p) order.push_back(p);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
        const AuctionPlayer &A = game->p[a], &B = game->p[b];
        return A.total() != B.total() ? A.total() > B.total() : A.coins > B.coins;
    });
    int w = game->winnerIndex();
    s.win = (w == 0);
    s.headline = s.win ? "勝利" : playerName(w) + " 獲勝";
    for (int p : order) s.rows.push_back({playerName(p), wan(game->p[p].total()), p == 0 ? ink() : textSub(), p == 0});
    const AuctionPlayer& me = game->p[0];
    bool tie = order.size() > 1 && game->p[order[0]].total() == game->p[order[1]].total();
    s.note = tie ? "同分：剩下金幣多的贏" : "你：支票 " + wan(me.chequeTotal()) + " + 金幣 " + wan(me.coins);
}

std::unique_ptr<Scene> createAuctionScene() {
    SoundCenter::get().music(SoundFX::AuctionMusic);
    return std::make_unique<AuctionScene>();
}
