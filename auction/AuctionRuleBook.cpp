#include "AuctionRuleBook.h"
#include <allegro5/allegro_primitives.h>
#include <cmath>
#include "../common/TableArt.h"
#include "../core/FontCenter.h"
#include "AuctionArt.h"

using namespace gfx;
using namespace tableart;
namespace au = auctionart;

namespace {
const ALLEGRO_COLOR SUB = rgb(78, 62, 48);   // 紙上的次要文字

void caption(const std::string& s, float x, float y, int align = ALLEGRO_ALIGN_CENTRE) {
    al_draw_text(FontCenter::get()[FontRole::Body], SUB, x, y, align, s.c_str());
}
}  // namespace

AuctionRuleBook::AuctionRuleBook() {
    // ---- 1. 快速上手 ----
    addPage({"快速上手",
             "遊戲分兩半。上半場用金幣喊價買房子，下半場把房子賣成支票。\n"
             "最後「支票 + 剩下的金幣」最多的人獲勝。號碼越大的房子越豪華，下半場也越值錢。",
             [this](const Rect& a) {
                 float colW = a.w / 3;
                 const char* cap[3] = {"喊價買房", "賣成支票", "錢最多的贏"};
                 for (int i = 0; i < 3; ++i) {
                     float cx = a.x + colW * i + colW / 2, base = a.y + 150;
                     if (i == 0) {
                         au::coin(cx - 30, base - 10, 18, 4);
                         au::deed({cx - 6, base - 128, 64, 90}, 22);
                     }
                     if (i == 1) au::cheque({cx - 60, base - 96, 120, 64}, 12);
                     if (i == 2) {
                         au::coin(cx - 20, base - 20, 18, 3);
                         au::cheque({cx - 10, base - 90, 80, 43}, 15);
                     }
                     if (i < 2) arrow(cx + 76, a.y + 100, cx + colW - 76, a.y + 100, rgba(52, 48, 44, 0.4f));
                     const char* num[3] = {"1", "2", "3"};
                     al_draw_text(FontCenter::get()[FontRole::SerifSmall], brass(), cx, a.y + 186, ALLEGRO_ALIGN_CENTRE, num[i]);
                     caption(cap[i], cx, a.y + 218);
                 }
             },
             true});

    // ---- 2. 上半場：喊價 ----
    addPage({"上半場：喊價",
             "每輪翻開和人數一樣多張房子，輪流：\n"
             "・喊價：打比目前更高的數字，按 Enter 或點號碼牌\n"
             "・不跟：點桌上的房子或牌堆，拿最小的那張，喊過的錢退一半\n"
             "最後剩下的人付全額，拿走最大的那張，下一輪先喊。\n"
             "買到的房子下一輪會蓋起來，別人只看得到張數。",
             [this](const Rect& a) {
                 const int v[4] = {4, 11, 19, 27};
                 for (int i = 0; i < 4; ++i) au::deed({a.x + 30 + i * 92.f, a.y + 40, 80, 112}, v[i]);
                 hairline({a.x + 26, a.y + 36, 88, 120}, brass(), 8);
                 caption("不跟：拿最小的、退一半", a.x + 106, a.y + 172);
                 hairline({a.x + 302, a.y + 36, 88, 120}, rgba(176, 70, 60, 0.8f), 8);
                 caption("最後一人：付全額", a.x + 346, a.y + 172);
             }});

    // ---- 3. 下半場：賣房 ----
    addPage({"下半場：賣房",
             "房子都拍完後，每輪翻開和人數一樣多張支票（0～15 萬）。\n"
             "大家同時蓋一張自己的房子，翻開後：號碼最大的拿最大張的支票，第二大的拿第二大張，依此類推。\n"
             "0 萬的支票是「跳票」，拿到等於白賣。",
             [this](const Rect& a) {
                 const int c[3] = {0, 7, 14};
                 const int d[3] = {3, 12, 26};
                 for (int i = 0; i < 3; ++i) {
                     float x = a.x + 30 + i * 140.f;
                     au::cheque({x, a.y + 30, 124, 66}, c[i]);
                     au::deed({x + 26, a.y + 110, 72, 100}, d[i]);
                 }
                 caption("房子越大 → 支票越大", a.x + 240, a.y + 222);
             }});

    // ---- 4. 計分與小技巧 ----
    addPage({"計分與小技巧",
             "支票加上剩下的金幣，總額最多的人獲勝；同分時金幣多的贏。\n"
             "小技巧：上半場不一定要搶最好的房子，便宜拿到中等的房子也很划算；\n"
             "下半場遇到大支票時出好房子，遇到「跳票」就出最爛的那間。",
             [this](const Rect& a) {
                 au::cheque({a.x + 40, a.y + 50, 140, 75}, 15);
                 au::cheque({a.x + 56, a.y + 70, 140, 75}, 9);
                 al_draw_text(FontCenter::get()[FontRole::SerifBig], brass(), a.x + 240, a.y + 80, ALLEGRO_ALIGN_CENTRE, "+");
                 au::coin(a.x + 320, a.y + 140, 22, 5);
                 caption("支票 + 金幣 = 總分", a.x + 200, a.y + 200);
             }});
}
