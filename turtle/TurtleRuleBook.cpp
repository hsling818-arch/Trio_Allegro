#include "TurtleRuleBook.h"
#include <allegro5/allegro_primitives.h>
#include <cmath>
#include "../common/TableArt.h"
#include "../core/FontCenter.h"
#include "TurtleArt.h"
#include "TurtleGame.h"

using namespace gfx;
using namespace tableart;
namespace ta = turtleart;

namespace {
const ALLEGRO_COLOR SUB = rgb(78, 62, 48);   // 紙上的次要文字

void caption(const std::string& s, float x, float y, int align = ALLEGRO_ALIGN_CENTRE) {
    al_draw_text(FontCenter::get()[FontRole::Body], SUB, x, y, align, s.c_str());
}
// 紙上的一格跑道：一顆踏腳石
void space(float cx, float cy, float size) {
    ta::stone(cx, cy + size * 0.12f, size * 0.82f, size * 0.62f, (unsigned)cx);
}
}  // namespace

TurtleRuleBook::TurtleRuleBook() {
    // ---- 1. 快速上手 ----
    addPage({"快速上手",
             "你不控制烏龜，而是「下注」：猜哪隻烏龜會贏。輪到你時做一件事：下注、擲骰，或放一片荷葉／爛泥。"
             "有烏龜衝過終點時比賽結束，錢最多的人獲勝。",
             [this](const Rect& a) {
                 float colW = a.w / 3;
                 const char* cap[3] = {"押一隻烏龜", "擲骰讓牠們跑", "錢最多的人贏"};
                 for (int i = 0; i < 3; ++i) {
                     float cx = a.x + colW * i + colW / 2, base = a.y + 150;
                     if (i == 0) {
                         ta::legTile({cx - 62, base - 96, 56, 72}, 0, 5);
                         ta::turtle(cx + 34, base - 10, 1.4f, 0, false);
                     }
                     if (i == 1) {
                         ta::shaker(cx - 30, base, 0.9f, 0, {});
                         float k = std::fmod(t, 2.f) / 2.f;
                         ta::die(cx + 14, base - 40 - std::sin(k * 3.14159f) * 30, 30, 2, 1 + (int)(t * 1.5f) % 3);
                     }
                     if (i == 2) {
                         al_draw_text(FontCenter::get()[FontRole::SerifBig], ink(), cx, base - 90, ALLEGRO_ALIGN_CENTRE, "12");
                         spaced(FontCenter::get()[FontRole::Tiny], SUB, cx, base - 20, ALLEGRO_ALIGN_CENTRE, "元", 0);
                     }
                     if (i < 2) arrow(cx + 76, a.y + 100, cx + colW - 76, a.y + 100, rgba(52, 48, 44, 0.4f));
                     const char* num[3] = {"1", "2", "3"};
                     al_draw_text(FontCenter::get()[FontRole::SerifSmall], brass(), cx, a.y + 186, ALLEGRO_ALIGN_CENTRE, num[i]);
                     caption(cap[i], cx, a.y + 218);
                 }
             },
             true});

    // ---- 2. 疊在一起 ----
    addPage({"疊在一起",
             "烏龜停在有烏龜的格子，會疊到最上面。\n"
             "下面的烏龜移動時，會把背上的全部一起載走。\n"
             "同一格裡，疊在越上面的越領先。",
             [this](const Rect& a) {
                 float s = 1.6f;
                 float k = std::fmod(t, 3.f) / 3.f;              // 0 ~ 1 循環
                 float e = std::min(1.f, std::max(0.f, (k - 0.25f) / 0.4f));
                 float x0 = a.x + 110, x1 = a.x + 300, y = a.y + 250;
                 space(x0, y - 20, 120);
                 space(x1, y - 20, 120);
                 // 綠龜背著黃龜一起移動到右邊那格（右邊原本有藍龜）
                 if (e < 1) ta::turtle(x1, y + 8, s, 3, false);
                 float x = x0 + (x1 - x0) * e, lift = std::sin(e * 3.14159f) * 40 + e * ta::stackStep(s);
                 if (e < 1) ta::turtleStack(x, y + 8 - lift, s, {2, 1}, false);
                 else ta::turtleStack(x1, y + 8, s, {3, 2, 1}, false);   // 到了：三隻疊成一疊
                 caption("綠龜走 1 格，黃龜跟著走", a.x + 205, a.y + 330);
             }});

    // ---- 3. 擲骰 ----
    addPage({"擲骰",
             "蓮蓬裡有 5 顆骰子，一隻烏龜一顆，每顆是 1～3 點。\n"
             "擲骰會隨機掉出一顆還沒出來的骰子，那隻烏龜就前進那麼多格。擲骰的人拿 1 元。\n"
             "5 顆都出來了，這一段就結束。",
             [this](const Rect& a) {
                 ta::shaker(a.x + 90, a.y + 230, 1.3f, 0, {});
                 for (int c = 0; c < TURTLES; ++c) {
                     bool out = c < 1 + (int)(t * 0.8f) % 5;
                     if (out) ta::die(a.x + 180 + c * 46.f, a.y + 180, 34, c, 1 + (c * 2) % 3);
                     else hairline({a.x + 180 + c * 46.f, a.y + 180, 34, 34}, rgba(52, 48, 44, 0.2f), 5);
                 }
                 caption("一段 = 5 顆骰子都擲出來", a.x + 280, a.y + 250);
             }});

    // ---- 4. 單段下注 ----
    addPage({"單段下注",
             "從竹竿上拿一張某顏色的木牌，猜那隻烏龜這一段結束時會領先。\n"
             "每色的牌是 5、3、2：越早拿越值錢。\n"
             "木牌上畫得很清楚：金牌是牠第一時拿的錢，銀牌是第二拿 1 元，叉叉是其他名次扣 1 元。",
             [this](const Rect& a) {
                 auto& fc = FontCenter::get();
                 ta::legTile({a.x + 40, a.y + 40, 70, 88}, 3, 5);
                 ta::legTile({a.x + 126, a.y + 40, 70, 88}, 3, 3);
                 ta::legTile({a.x + 212, a.y + 40, 70, 88}, 3, 2);
                 const char* rows[3][2] = {{"第一", "+ 牌上的錢"}, {"第二", "+1"}, {"其他", "-1"}};
                 for (int i = 0; i < 3; ++i) {
                     float y = a.y + 180 + i * 48.f;
                     al_draw_text(fc[FontRole::Heading], ink(), a.x + 40, y, 0, rows[i][0]);
                     al_draw_text(fc[i == 0 ? FontRole::Body : FontRole::SerifSmall], i == 2 ? warn() : ink(), a.x + 150, y + (i == 0 ? 3 : -2), 0, rows[i][1]);
                     al_draw_line(a.x + 40, y + 38, a.x + 340, y + 38, rgba(52, 48, 44, 0.1f), 1);
                 }
             }});

    // ---- 5. 觀眾板 ----
    addPage({"荷葉與爛泥",
             "每人有一片，一面是荷葉、一面是爛泥。放在沒有烏龜的石頭上（不能放第 1 顆，也不能貼著別人的）。\n"
             "烏龜停上來：荷葉會把牠彈到前面一格；爛泥會讓牠滑回後面一格，並鑽到那一疊的最下面。\n"
             "每停一次，主人拿 1 元（板上的印章就是主人）。放下去就不能移動或翻面，這一段結束時才全部飛回主人手上，下一段再重新放。",
             [this](const Rect& a) {
                 float y = a.y + 120;
                 for (int i = 0; i < 3; ++i) space(a.x + 70 + i * 120.f, y, 100);
                 ta::spectator(a.x + 190, y + 4, 26, 1, 0);
                 float k = std::fmod(t, 3.f) / 3.f, e = std::min(1.f, k / 0.7f);
                 float x = a.x + 70 + e * 240, lift = std::sin(e * 2 * 3.14159f) * 30;   // 跳兩下：先到觀眾板，再往前一格
                 ta::turtle(x, y + 30 - std::fabs(lift), 1.4f, 0, false);
                 caption("荷葉：再往前跳一格", a.x + 190, y + 70);

                 float y2 = a.y + 300;
                 for (int i = 0; i < 2; ++i) space(a.x + 130 + i * 120.f, y2, 100);
                 ta::spectator(a.x + 250, y2 + 4, 26, -1, 2);
                 ta::turtle(a.x + 130, y2 + 30, 1.4f, 4, false);
                 caption("爛泥：滑回去，鑽到最下面", a.x + 190, y2 + 70);
             }});

    // ---- 6. 終局下注 ----
    addPage({"冠軍與墊底",
             "你每色有一張卡，可以拿來押那隻烏龜「最後奪冠」或「最後墊底」，同一色只能押一次。\n"
             "每個人的卡背是自己的顏色。墊子上的卡由左往右排，越左越早放。\n比賽結束時，猜對的人依下注的先後拿墊子上寫的金額；猜錯扣 1 元。\n"
             "越早押越賺，但也越難猜。",
             [this](const Rect& a) {
                 ta::raceCard({a.x + 40, a.y + 30, 64, 88}, 2, 0);
                 arrow(a.x + 120, a.y + 74, a.x + 170, a.y + 74, rgba(52, 48, 44, 0.45f));
                 const int who[3] = {2, 0, 1};
                 for (int i = 0; i < 3; ++i) ta::cardBack({a.x + 190 + i * 26.f, a.y + 30, 64, 88}, who[i]);
                 caption("背面朝上：看得到是誰、第幾張，看不到押誰", a.x + 248, a.y + 132);
                 auto& fc = FontCenter::get();
                 const int pay[5] = {8, 5, 3, 2, 1};
                 for (int i = 0; i < 5; ++i) {
                     float x = a.x + 50 + i * 68.f;
                     al_draw_text(fc[FontRole::Serif], ink(), x, a.y + 220, ALLEGRO_ALIGN_CENTRE, std::to_string(pay[i]).c_str());
                     caption("第 " + std::to_string(i + 1), x, a.y + 268);
                 }
                 caption("猜對的人，依下注先後", a.x + 186, a.y + 310);
             }});

    // ---- 7. 結束 ----
    addPage({"遊戲結束",
             "任何一隻烏龜衝過終點線，比賽馬上結束。\n"
             "先結算這一段的單段下注，再結算冠軍與墊底。錢最多的人獲勝。",
             [](const Rect& a) {
                 auto& fc = FontCenter::get();
                 const char* steps[4] = {"有烏龜衝過終點線", "結算這一段", "結算冠軍與墊底", "錢最多的人獲勝"};
                 for (int i = 0; i < 4; ++i) {
                     float y = a.y + 40 + i * 86.f;
                     al_draw_circle(a.x + 40, y, 9, brass(), 1.4f);
                     if (i < 3) al_draw_line(a.x + 40, y + 12, a.x + 40, y + 74, rgba(52, 48, 44, 0.25f), 1);
                     al_draw_text(fc[FontRole::Heading], ink(), a.x + 70, y - 13, 0, steps[i]);
                 }
             }});

    // ---- 8. 電腦怎麼想 ----
    addPage({"電腦怎麼想",
             "這一段剩下的骰子，「哪顆先出、各擲幾點」最多約 2.9 萬種，電腦全部列出來，算出每隻烏龜這一段拿第一的機率；"
             "整場的冠軍則是模擬比賽跑完幾千次來估計。\n"
             "接著替每個能做的行動算期望值（例如 5 × 第一的機率 + 1 × 第二的機率 - 1 × 其他），選最高的。\n"
             "遊戲中按「勝率」，可以看到同一張表。",
             [this](const Rect& a) {
                 auto& fc = FontCenter::get();
                 const float p[5] = {0.46f, 0.21f, 0.18f, 0.1f, 0.05f};
                 for (int c = 0; c < TURTLES; ++c) {
                     float y = a.y + 40 + c * 60.f;
                     ta::turtle(a.x + 40, y + 22, 0.9f, c, false);
                     float grow = std::min(1.f, t / 1.2f);
                     al_draw_filled_rectangle(a.x + 90, y, a.x + 340, y + 8, rgba(52, 48, 44, 0.08f));
                     al_draw_filled_rectangle(a.x + 90, y, a.x + 90 + 250 * p[c] * grow, y + 8, ta::color(c));
                     al_draw_text(fc[FontRole::SerifTiny], ink(), a.x + 350, y - 4, 0,
                                  (std::to_string((int)std::lround(p[c] * 100 * grow)) + "%").c_str());
                 }
             }});

    // ---- 9. 操作 ----
    addPage({"操作一覽", "",
             [](const Rect& a) {
                 auto& fc = FontCenter::get();
                 const char* rows[][3] = {{"單段下注", "點竹竿上掛的木牌", ""},
                                          {"擲骰", "點池塘中間的蓮蓬", "Space"},
                                          {"押冠軍 / 墊底", "點下方一張卡，再點「冠軍」或「墊底」的墊子", ""},
                                          {"荷葉 / 爛泥", "點下方的荷葉，再點一顆空的石頭", ""},
                                          {"翻面", "拿著荷葉時按右鍵", "R / F"},
                                          {"勝率表", "「勝率」按鈕", "O"},
                                          {"取消", "右鍵、點空白處", "Esc"},
                                          {"規則", "按鈕", "H"}};
                 spaced(fc[FontRole::Tiny], SUB, a.x + 200, a.y, 0, "滑鼠", 4);
                 spaced(fc[FontRole::Tiny], SUB, a.x + 600, a.y, 0, "鍵盤", 4);
                 for (int i = 0; i < 8; ++i) {
                     float y = a.y + 34 + i * 42.f;
                     al_draw_text(fc[FontRole::Heading], ink(), a.x, y, 0, rows[i][0]);
                     al_draw_text(fc[FontRole::Body], SUB, a.x + 200, y + 3, 0, rows[i][1]);
                     al_draw_text(fc[FontRole::SerifSmall], ink(), a.x + 600, y, 0, rows[i][2]);
                     al_draw_line(a.x, y + 36, a.x + a.w, y + 36, rgba(52, 48, 44, 0.08f), 1);
                 }
             },
             true});
}
