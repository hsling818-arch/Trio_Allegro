#include "TraderRuleBook.h"
#include <allegro5/allegro_primitives.h>
#include <cmath>
#include "../common/TableArt.h"
#include "../core/Config.h"
#include "../core/FontCenter.h"
#include "TraderArt.h"
#include "TraderGame.h"

using namespace gfx;
using namespace tableart;
namespace tr = traderart;

namespace {
const ALLEGRO_COLOR SUB = rgb(78, 62, 48);   // 紙上的次要文字

void caption(const std::string& s, float x, float y, int align = ALLEGRO_ALIGN_CENTRE) {
    al_draw_text(FontCenter::get()[FontRole::Body], SUB, x, y, align, s.c_str());
}
// 規則書用的範例卡（固定的數值，圖例每次都一樣）
ShopCard sample(int tier, int bonus, int points, std::array<int, GOODS> cost) {
    ShopCard c;
    c.id = tier * 7 + bonus;
    c.tier = tier;
    c.bonus = bonus;
    c.points = points;
    c.cost = cost;
    return c;
}
}  // namespace

TraderRuleBook::TraderRuleBook() {
    // ---- 1. 快速上手 ----
    addPage({"快速上手",
             "你是港口的商號老闆。輪到你時做一件事：進貨、簽約，或開一家店。\n"
             "店會讓你以後買東西更便宜，有的還有聲望分數。先到 " + std::to_string(config::traderWinPoints) + " 分的那一輪結束時，分數最高的人獲勝。",
             [this](const Rect& a) {
                 float colW = a.w / 3;
                 const char* cap[3] = {"進貨", "開店", "分數夠高"};
                 for (int i = 0; i < 3; ++i) {
                     float cx = a.x + colW * i + colW / 2, base = a.y + 150;
                     if (i == 0) {
                         tr::chip(cx - 34, base - 20, 22, 1, 2);
                         tr::chip(cx, base - 10, 22, 3, 3);
                         tr::chip(cx + 34, base - 20, 22, 4, 1);
                     }
                     if (i == 1) tr::card({cx - 38, base - 112, 76, 106}, sample(1, 3, 2, {0, 2, 0, 0, 4}));
                     if (i == 2) {
                         al_draw_text(FontCenter::get()[FontRole::SerifBig], ink(), cx, base - 96, ALLEGRO_ALIGN_CENTRE, std::to_string(config::traderWinPoints).c_str());
                         spaced(FontCenter::get()[FontRole::Tiny], SUB, cx, base - 34, ALLEGRO_ALIGN_CENTRE, "分", 0);
                     }
                     if (i < 2) arrow(cx + 76, a.y + 100, cx + colW - 76, a.y + 100, rgba(52, 48, 44, 0.4f));
                     const char* num[3] = {"1", "2", "3"};
                     al_draw_text(FontCenter::get()[FontRole::SerifSmall], brass(), cx, a.y + 186, ALLEGRO_ALIGN_CENTRE, num[i]);
                     caption(cap[i], cx, a.y + 218);
                 }
             },
             true});

    // ---- 2. 進貨 ----
    addPage({"進貨",
             "從交易所拿貨，兩種拿法選一種：\n"
             "・三種不同的貨，各拿 1 個（點三下）\n"
             "・同一種拿 2 個（同一疊點兩下），但那一疊要還剩 4 個以上\n"
             "選錯了就右鍵點那一疊放回。\n"
             "手上的籌碼最多 " + std::to_string(config::traderHandLimit) + " 個，超過了要自己挑幾個放回去。",
             [this](const Rect& a) {
                 float y = a.y + 120;
                 for (int i = 0; i < 3; ++i) tr::chip(a.x + 70 + i * 58.f, y, 24, i, 1);
                 caption("三種不同，各 1 個", a.x + 128, y + 40);
                 float bob = 4 * std::sin(t * 3);
                 tr::chip(a.x + 340, y + 10, 24, 3, 4);
                 tr::chip(a.x + 340, y - 46 + bob, 24, 3, 2);
                 caption("同一種 2 個（剩 4 個以上）", a.x + 340, y + 40);
                 hairline({a.x + 40, a.y + 210, a.w - 80, 44}, rgba(52, 48, 44, 0.2f), 8);
                 caption("手上最多 " + std::to_string(config::traderHandLimit) + " 個", a.x + a.w / 2, a.y + 222);
             }});

    // ---- 3. 開店與折扣 ----
    addPage({"開店",
             "付卡片左下角的貨，就能開這家店。開了的店永遠讓你少付 1 個「上方色帶那種貨」。\n"
             "店開得越多越便宜，到後來不用付錢也能開店。左上角的白字是聲望分數。",
             [this](const Rect& a) {
                 ShopCard c = sample(2, 4, 4, {0, 6, 3, 0, 0});
                 tr::card({a.x + 40, a.y + 30, 104, 146}, c);
                 caption("價格：茶葉 6、煤 3", a.x + 92, a.y + 196);
                 // 已經開的店：兩家茶葉 → 茶葉少付 2
                 for (int i = 0; i < 2; ++i) tr::card({a.x + 230, a.y + 40 + i * 18.f, 80, 112}, sample(0, 1, 0, {1, 0, 1, 1, 1}));
                 arrow(a.x + 168, a.y + 100, a.x + 220, a.y + 100, rgba(52, 48, 44, 0.4f));
                 caption("兩家茶葉店：茶葉少付 2", a.x + 270, a.y + 196);
                 al_draw_text(FontCenter::get()[FontRole::SerifBig], brass(), a.x + 380, a.y + 80, 0, "-2");
             }});

    // ---- 4. 簽約與銀元 ----
    addPage({"簽約與銀元",
             "買不起但不想被別人搶走？簽約：把市場上（或牌堆最上面）的一張卡收到手上，之後再開。\n"
             "簽約時拿 1 個銀元。銀元是萬用的，可以當任何一種貨付。手上最多簽 3 張。",
             [this](const Rect& a) {
                 tr::card({a.x + 50, a.y + 40, 96, 134}, sample(1, 2, 2, {2, 0, 3, 0, 3}));
                 arrow(a.x + 170, a.y + 108, a.x + 236, a.y + 108, rgba(52, 48, 44, 0.4f));
                 tr::chip(a.x + 300, a.y + 140, 40, SILVER, 2);
                 caption("簽約 +1 銀元", a.x + 300, a.y + 200);
                 caption("最多 3 張", a.x + 98, a.y + 200);
             }});

    // ---- 5. 大買家與結束 ----
    addPage({"大買家與結束",
             "你的店湊到大買家牌上的條件（例如棉花 4 家、茶葉 4 家），回合結束時他就會上門：+" + std::to_string(config::traderBuyer) + " 分，不用做任何事。\n"
             "有人到 " + std::to_string(config::traderWinPoints) + " 分時，這一輪走完（每個人走的次數一樣）就結束。分數最高的贏，同分時店比較少的贏。",
             [this](const Rect& a) {
                 Buyer b;
                 b.need = {4, 4, 0, 0, 0};
                 tr::buyer({a.x + 60, a.y + 50, 120, 120}, b);
                 for (int g = 0; g < 2; ++g)
                     for (int i = 0; i < 4; ++i) tr::card({a.x + 250 + g * 70.f, a.y + 40 + i * 14.f, 56, 78}, sample(0, g, 0, {0, 1, 1, 1, 1}));
                 caption("店湊齊 → 大買家上門 +" + std::to_string(config::traderBuyer), a.x + 210, a.y + 210);
             }});
}
