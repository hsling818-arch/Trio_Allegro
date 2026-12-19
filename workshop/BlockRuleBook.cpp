#include "BlockRuleBook.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include "../core/FontCenter.h"
#include "PieceArt.h"
#include "PuzzleArt.h"
#include "../common/TableArt.h"

using namespace gfx;
using namespace tableart;

namespace {
const ALLEGRO_COLOR SUB = rgb(78, 62, 48);   // 紙上的次要文字

// 用字串畫出拼圖形狀：'#' = 洞
PuzzleCard makeCard(std::vector<std::string> rows, int pts, int reward, bool adv) {
    PuzzleCard c;
    c.id = 0;
    c.points = pts;
    c.reward = reward;
    c.advanced = adv;
    c.h = (int)rows.size();
    c.w = 0;
    for (int y = 0; y < c.h; ++y) {
        c.w = std::max(c.w, (int)rows[y].size());
        for (int x = 0; x < (int)rows[y].size(); ++x) c.mask[y][x] = rows[y][x] == '#';
    }
    return c;
}

// 紙上的小卡片（帶一點陰影）
void paperCard(const PuzzleCard& c, const Rect& r, const PuzzleCard* base = nullptr) {
    al_draw_filled_rounded_rectangle(r.x + 2, r.y + 4, r.x + r.w + 2, r.y + r.h + 4, 4, 4, rgba(0, 0, 0, 0.18f));
    puzzleart::card(c, r, base);
}

void caption(const std::string& s, float x, float y, int align = ALLEGRO_ALIGN_CENTRE) {
    al_draw_text(FontCenter::get()[FontRole::Body], SUB, x, y, align, s.c_str());
}

void lockRow(float cx, float y, int n) {
    float s = 16, gap = 22;
    for (int i = 0; i < n; ++i) pieceart::lock(cx - n * gap / 2 + i * gap + 3, y, s);
}
}  // namespace

// 方塊計畫的規則書：只放內容，翻頁、紙張都繼承自 RuleBook
BlockRuleBook::BlockRuleBook() {
    small1 = makeCard({"##", "#."}, 1, P2, false);
    small1Done = small1;
    small1Done.place(baseShape(P3L).rotated(), P3L, 0, 0);
    big1 = makeCard({"###", "##.", "#.."}, 2, P1, false);
    colCards[0] = makeCard({"##", "##"}, 1, P1, false);
    colCards[1] = makeCard({"###", ".#.", ".#."}, 3, P3I, true);
    colCards[2] = makeCard({"#.", "##"}, 2, P2, false);

    // ---- 1. 快速上手 ----
    addPage({"快速上手",
                     "每一輪對手先拿，接著換你：你有 3 個行動。用小拼塊完成小拼圖，換到更大的拼塊，再去完成分數高的灰色拼圖。"
                     "牌堆用完時，分數比對手高就贏。",
                     [this](const Rect& a) {
                         float colW = a.w / 3;
                         for (int i = 0; i < 3; ++i) {
                             float cx = a.x + colW * i + colW / 2;
                             Rect r = {cx - 56, a.y + 30, 112, 134};
                             if (i == 0) paperCard(small1, r);
                             if (i == 1) {
                                 paperCard(small1, r);
                                 float px, py, cell = puzzleart::cellSize(r);
                                 puzzleart::origin(small1, r, px, py);
                                 float k = std::fmod(t, 2.4f) / 2.4f;
                                 float drop = (1 - std::min(1.f, k * 1.6f)) * 26;
                                 pieceart::shape(baseShape(P3L).rotated(), P3L, px, py - drop, cell, 0.95f);
                             }
                             if (i == 2) {
                                 paperCard(small1Done, {r.x - 22, r.y, r.w, r.h});
                                 pieceart::shape(baseShape(P2), P2, r.x + r.w - 6, r.y + r.h - 30, 18);
                                 al_draw_text(FontCenter::get()[FontRole::SerifSmall], ink(), r.x + r.w + 10, r.y + 12, 0, "+1");
                             }
                             if (i < 2) arrow(cx + 72, a.y + 97, cx + colW - 72, a.y + 97, rgba(52, 48, 44, 0.4f));
                             const char* num[3] = {"1", "2", "3"};
                             const char* cap[3] = {"拿一張拼圖", "把拼塊放進去", "完成：拿回拼塊、得分、拿獎勵"};
                             al_draw_text(FontCenter::get()[FontRole::SerifSmall], brass(), cx, a.y + 186, ALLEGRO_ALIGN_CENTRE, num[i]);
                             caption(cap[i], cx, a.y + 218);
                         }
                     },
                     true});

    // ---- 2. 你的回合 ----
    addPage({"你的回合：3 個行動",
                     "同一種行動可以重複做。3 個行動用完回合就結束，也可以按「結束回合」提早結束。",
                     [this](const Rect& a) {
                         auto& fc = FontCenter::get();
                         struct Row { const char* name; const char* desc; };
                         const Row rows[5] = {{"拿拼圖", "從左邊市場拿一張，手上最多 4 張"},
                                              {"拿 1 級拼塊", "點拼塊等級表上的單格"},
                                              {"升級", "交回一個拼塊，換最多高一級的拼塊"},
                                              {"放拼塊", "把一個拼塊放進手上的拼圖"},
                                              {"大師行動", "每張拼圖各放一片，只算一個行動（每回合一次）"}};
                         for (int i = 0; i < 5; ++i) {
                             float y = a.y + 10 + i * 52.f, ix = a.x + 40;
                             if (i == 0) paperCard(small1, {ix - 16, y - 4, 32, 38});
                             if (i == 1) pieceart::shape(baseShape(P1), P1, ix - 10, y + 6, 20);
                             if (i == 2) {
                                 pieceart::shape(baseShape(P2), P2, ix - 30, y + 10, 13);
                                 arrow(ix, y + 16, ix + 10, y + 16, rgba(52, 48, 44, 0.5f));
                                 pieceart::shape(baseShape(P3L), P3L, ix + 14, y + 3, 13);
                             }
                             if (i == 3) {
                                 pieceart::recess({{0, 0}}, ix - 14, y + 4, 24, false);
                                 pieceart::shape(baseShape(P1), P1, ix - 14, y + 4, 24);
                             }
                             if (i == 4) {
                                 pieceart::medal(ix, y + 16, 20);
                                 al_draw_text(fc[FontRole::Tiny], ink(), ix, y + 7, ALLEGRO_ALIGN_CENTRE, "大師");
                             }
                             al_draw_text(fc[FontRole::Heading], ink(), a.x + 110, y + 2, 0, rows[i].name);
                             al_draw_text(fc[FontRole::Body], SUB, a.x + 260, y + 6, 0, rows[i].desc);
                         }
                     },
                     true});

    // ---- 3. 市場與鎖 ----
    addPage({"市場與鎖",
                     "從市場拿一張拼圖到手上。欄位上方有鎖頭時，對手不能拿那一欄的拼圖。\n"
                     "你從有鎖的欄位拿拼圖時，要把一個鎖交給對手，對手之後會用它去鎖別的欄位。",
                     [this](const Rect& a) {
                         const int locks[3] = {2, 0, 1};
                         for (int c = 0; c < 3; ++c) {
                             float cx = a.x + 70 + c * 130.f;
                             lockRow(cx, a.y + 40, locks[c]);
                             if (locks[c] == 0) caption("開放", cx, a.y + 34);
                             for (int r = 0; r < 2; ++r) {
                                 Rect rc = {cx - 50, a.y + 76 + r * 136.f, 100, 120};
                                 paperCard(r == 0 ? colCards[c] : colCards[(c + 1) % 3], rc);
                                 if (c == 0 && r == 0) hairline({rc.x - 4, rc.y - 4, rc.w + 8, rc.h + 8}, brass(), 4);
                             }
                         }
                         // 拿走框起來的那張：這欄有 2 個鎖，要交 1 個給對手
                         caption("拿這張 → 交 1 個鎖給對手", a.x + 20, a.y + 366, ALLEGRO_ALIGN_LEFT);
                     }});

    // ---- 4. 拼塊與升級 ----
    addPage({"拼塊等級與升級",
                     "拼塊分成 1～4 級，越高級越大。\n"
                     "拿 1 級拼塊：點等級表上的單格。\n"
                     "升級：拿起你的一個拼塊，放到等級表上發亮的拼塊，就會交換。最多升一級，也可以換成同級或更低級。",
                     [this](const Rect& a) {
                         auto& fc = FontCenter::get();
                         float cell = 16;
                         Rect p2{}, p3l{};
                         for (int lvl = 1; lvl <= 4; ++lvl) {
                             float cy = a.y + 50 + (lvl - 1) * 84.f;
                             al_draw_text(fc[FontRole::SerifSmall], ink(), a.x + 20, cy - 12, 0, std::to_string(lvl).c_str());
                             float x = a.x + 64;
                             for (int ty = 0; ty < PIECE_COUNT; ++ty) {
                                 if (pieceLevel(ty) != lvl) continue;
                                 Shape s = baseShape(ty);
                                 Rect r = {x, cy - s.height() * cell / 2, s.width() * cell, s.height() * cell};
                                 pieceart::shape(s, ty, r.x, r.y + cell * 0.12f, cell, 1, cell * 0.24f);
                                 if (ty == P2) p2 = r;
                                 if (ty == P3L) p3l = r;
                                 x += s.width() * cell + 20;
                             }
                             if (lvl < 4) al_draw_line(a.x + 20, cy + 40, a.x + a.w - 20, cy + 40, rgba(52, 48, 44, 0.12f), 1);
                         }
                         float p = 0.6f + 0.4f * (float)std::sin(t * 4);
                         hairline({p3l.x - 6, p3l.y - 6, p3l.w + 12, p3l.h + 12}, rgba(90, 140, 90, p), 3);
                         hairline({p2.x - 6, p2.y - 6, p2.w + 12, p2.h + 12}, brass(), 3);
                         arrow(p2.cx(), p2.y + p2.h + 8, p3l.cx() - 4, p3l.y - 10, rgba(52, 48, 44, 0.5f));
                         caption("+1 級", p3l.x + p3l.w + 18, p3l.y + 8, ALLEGRO_ALIGN_LEFT);
                     }});

    // ---- 5. 放拼塊與完成 ----
    addPage({"放拼塊、完成拼圖",
                     "拿起拼塊移到拼圖上，綠色表示放得下。右鍵或 R 旋轉、F 翻面。\n"
                     "拼圖填滿就完成：放上去的拼塊全部拿回來，並得到左上角的分數與右上角的獎勵拼塊。",
                     [this](const Rect& a) {
                         Rect r = {a.x + 40, a.y + 20, 170, 204};
                         PuzzleCard c = big1;
                         c.place(baseShape(P3I), P3I, 0, 0);
                         paperCard(c, r);
                         float px, py, cell = puzzleart::cellSize(r);
                         puzzleart::origin(c, r, px, py);
                         float k = std::fmod(t, 3.f) / 3.f;
                         Shape held = baseShape(P3L).rotated();   // 剩下的 L 形
                         bool landed = k > 0.6f;
                         if (!landed) {
                             for (auto& cl : held.cells)
                                 al_draw_filled_rectangle(px + cl.x * cell, py + (1 + cl.y) * cell, px + (cl.x + 1) * cell,
                                                          py + (2 + cl.y) * cell, rgba(80, 170, 100, 0.35f));
                             float lift = (0.6f - k) * 40;
                             pieceart::shape(held, P3L, px, py + cell - lift, cell, 0.95f, cell * 0.2f);
                         } else {
                             pieceart::shape(held, P3L, px, py + cell, cell, 1.f, cell * 0.12f);
                         }
                         // 完成之後
                         arrow(a.x + 230, a.y + 122, a.x + 280, a.y + 122, rgba(52, 48, 44, 0.45f));
                         al_draw_text(FontCenter::get()[FontRole::SerifBig], ink(), a.x + 300, a.y + 70, 0, "+2");
                         caption("分數", a.x + 300, a.y + 126, ALLEGRO_ALIGN_LEFT);
                         pieceart::shape(baseShape(P1), P1, a.x + 300, a.y + 190, 22);
                         caption("獎勵拼塊", a.x + 300, a.y + 224, ALLEGRO_ALIGN_LEFT);
                         pieceart::shape(baseShape(P3I), P3I, a.x + 40, a.y + 290, 22);
                         pieceart::shape(held, P3L, a.x + 130, a.y + 270, 22);
                         caption("放上去的拼塊全部拿回來", a.x + 40, a.y + 340, ALLEGRO_ALIGN_LEFT);
                     }});

    // ---- 6. 大師行動 ----
    addPage({"大師行動",
                     "每回合可以用一次。點金幣後，在每張手上的拼圖各放一片拼塊，再點金幣確認。\n"
                     "不管放了幾片，都只算一個行動。右鍵可以取消。",
                     [this](const Rect& a) {
                         PuzzleCard c1 = small1, c2 = colCards[2];
                         PuzzleCard g1 = c1, g2 = c2;
                         g1.place(baseShape(P1), P1, 0, 0);
                         g2.place(baseShape(P2).rotated(), P2, 0, 0);
                         paperCard(g1, {a.x + 30, a.y + 30, 140, 168}, &c1);
                         paperCard(g2, {a.x + 200, a.y + 30, 140, 168}, &c2);
                         float cx = a.x + 185, cy = a.y + 290;
                         pieceart::medal(cx, cy, 36);
                         al_draw_text(FontCenter::get()[FontRole::Heading], ink(), cx, cy - 13, ALLEGRO_ALIGN_CENTRE, "大師");
                         caption("= 1 個行動", cx, cy + 44);
                     }});

    // ---- 7. 對手 ----
    addPage({"對手怎麼行動",
                     "每一輪由對手先行動：拿走「沒有鎖的欄位」中分數最高的拼圖。\n"
                     "接著把它所有的鎖放到那一欄，並從其他兩欄各移一個鎖過去。\n"
                     "如果輪到對手時三欄都有鎖，它這回合什麼都不拿，只把每欄拿掉一個鎖。",
                     [this](const Rect& a) {
                         const int locks[3] = {1, 0, 2};
                         for (int c = 0; c < 3; ++c) {
                             float cx = a.x + 70 + c * 130.f;
                             lockRow(cx, a.y + 40, locks[c]);
                             Rect rc = {cx - 50, a.y + 76, 100, 120};
                             paperCard(colCards[(c + 2) % 3], rc);
                             if (c == 1) {
                                 float p = 0.5f + 0.5f * (float)std::sin(t * 5);
                                 hairline({rc.x - 5, rc.y - 5, rc.w + 10, rc.h + 10}, rgba(180, 80, 60, 0.4f + 0.5f * p), 4);
                             }
                         }
                         arrow(a.x + 200, a.y + 212, a.x + 200, a.y + 270, rgba(52, 48, 44, 0.45f));
                         puzzleart::back({a.x + 170, a.y + 280, 60, 72});
                         caption("對手的得分堆", a.x + 200, a.y + 362);
                     }});

    // ---- 8. 終局 ----
    addPage({"遊戲結束與計分",
                     "最後修飾：還可以繼續把拼塊放進拼圖，但每放一片扣 1 分，完成的拼圖也不給獎勵。\n"
                     "計分：完成的拼圖分數，減去最後修飾的扣分，再減去未完成拼圖的分數。\n"
                     "平手算對手獲勝。",
                     [this](const Rect& a) {
                         auto& fc = FontCenter::get();
                         const char* steps[4] = {"牌堆用完", "打完這一輪", "最後一輪：對手 → 你", "最後修飾，然後計分"};
                         for (int i = 0; i < 4; ++i) {
                             float y = a.y + 40 + i * 86.f;
                             al_draw_circle(a.x + 40, y, 9, brass(), 1.4f);
                             if (i < 3) al_draw_line(a.x + 40, y + 12, a.x + 40, y + 74, rgba(52, 48, 44, 0.25f), 1);
                             al_draw_text(fc[FontRole::Heading], ink(), a.x + 70, y - 13, 0, steps[i]);
                         }
                     }});

    // ---- 9. 操作 ----
    addPage({"操作一覽", "",
                     [this](const Rect& a) {
                         auto& fc = FontCenter::get();
                         const char* rows[][3] = {{"拿起拼塊", "點桌上自己的拼塊（可拖曳）", "1 – 9"},
                                                  {"放下拼塊", "移到拼圖上，綠色時點一下", ""},
                                                  {"旋轉 / 翻面", "右鍵", "R / F"},
                                                  {"拿 1 級拼塊", "點等級表上的單格", "T"},
                                                  {"升級", "拿著拼塊點等級表上發亮的拼塊", ""},
                                                  {"大師行動", "點金幣，放完再點一次確認", "A · Enter"},
                                                  {"結束回合", "按鈕", "E"},
                                                  {"取消", "點空白處", "Esc"},
                                                  {"規則", "按鈕", "H"}};
                         spaced(fc[FontRole::Tiny], SUB, a.x + 200, a.y, 0, "滑鼠", 4);
                         spaced(fc[FontRole::Tiny], SUB, a.x + 560, a.y, 0, "鍵盤", 4);
                         for (int i = 0; i < 9; ++i) {
                             float y = a.y + 34 + i * 40.f;
                             al_draw_text(fc[FontRole::Heading], ink(), a.x, y, 0, rows[i][0]);
                             al_draw_text(fc[FontRole::Body], SUB, a.x + 200, y + 3, 0, rows[i][1]);
                             al_draw_text(fc[FontRole::SerifSmall], ink(), a.x + 560, y, 0, rows[i][2]);
                             al_draw_line(a.x, y + 34, a.x + a.w, y + 34, rgba(52, 48, 44, 0.08f), 1);
                         }
                     },
                     true});
}
