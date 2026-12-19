#include "TraderArt.h"
#include <algorithm>
#include <cmath>
#include "../common/TableArt.h"
#include "../core/Config.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"

using namespace gfx;

namespace {
const float PI = 3.14159265f;
const ALLEGRO_COLOR CREAM = {0.99f, 0.97f, 0.92f, 1};
const ALLEGRO_COLOR SEPIA = {0.44f, 0.35f, 0.26f, 1};
const ALLEGRO_COLOR GILT = {0.84f, 0.70f, 0.41f, 1};

ALLEGRO_BITMAP* art(const std::string& name) { return ImageCenter::get().get("assets/trader/" + name + ".png"); }

// 等比例縮放，塞進以 (cx, cy) 為中心、最大 w × h 的框
void fit(ALLEGRO_BITMAP* b, float cx, float cy, float w, float h, float alpha) {
    float s = std::min(w / al_get_bitmap_width(b), h / al_get_bitmap_height(b));
    float dw = al_get_bitmap_width(b) * s, dh = al_get_bitmap_height(b) * s;
    image(b, {cx - dw / 2, cy - dh / 2, dw, dh}, alpha);
}

// 換成剛好那個大小的字型，回傳還要再縮放多少（接近 1，字才不會糊）
ALLEGRO_FONT* crispFont(ALLEGRO_FONT* f, float scale, float& localScale) {
    float cur = currentScale();
    if (cur <= 0) cur = 1;
    float leftover;
    ALLEGRO_FONT* g = FontCenter::get().atScale(f, scale * cur, leftover);
    localScale = leftover / cur;
    return g;
}

// 文字放大／縮小（(x, y) = 文字的中心高度）
void textAt(ALLEGRO_FONT* f, ALLEGRO_COLOR c, float x, float y, float scale, int flags, const std::string& s) {
    float ls;
    f = crispFont(f, scale, ls);
    if (std::fabs(ls - 1) < 0.05f && std::fabs(currentScale() - 1) < 0.01f) {   // 幾乎不用縮放：直接畫在整數像素上，最銳利
        al_draw_text(f, c, std::round(x), std::round(y - al_get_font_line_height(f) / 2.f), flags, s.c_str());
        return;
    }
    Local l(x, y, 0, ls);
    al_draw_text(f, c, 0, -al_get_font_line_height(f) / 2.f, flags, s.c_str());
}
// 有外框的文字（卡片上的白色分數）
void textOutlinedAt(ALLEGRO_FONT* f, ALLEGRO_COLOR fill, ALLEGRO_COLOR edge, float x, float y, float scale, const std::string& s) {
    float ls;
    f = crispFont(f, scale, ls);
    Local l(x, y, 0, ls);
    float y0 = -al_get_font_line_height(f) / 2.f;
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            if (dx || dy) al_draw_text(f, edge, dx * 1.5f, y0 + dy * 1.5f, ALLEGRO_ALIGN_CENTRE, s.c_str());
    al_draw_text(f, fill, 0, y0, ALLEGRO_ALIGN_CENTRE, s.c_str());
}

void diamond(float x, float y, float r, ALLEGRO_COLOR c) {
    al_draw_filled_triangle(x - r, y, x + r, y, x, y - r, c);
    al_draw_filled_triangle(x - r, y, x + r, y, x, y + r, c);
}
// 卡片上方色帶的顏色（棉花的象牙白在米色卡上看不清楚 → 用沙色）
ALLEGRO_COLOR bandColor(int k) {
    static const int c[GOODS][3] = {{204, 192, 164}, {62, 126, 78}, {58, 58, 66}, {112, 62, 40}, {228, 176, 40}};
    return rgb(c[k][0], c[k][1], c[k][2]);
}
bool lightGood(int k) { return k == 0 || k == 4; }   // 淺色的貨：上面的字要用深色
}  // namespace

namespace traderart {

ALLEGRO_COLOR goodColor(int k) {
    static const int c[TOKEN_KINDS][3] = {{236, 230, 212}, {56, 128, 76}, {48, 48, 54}, {116, 64, 40}, {238, 186, 40}, {200, 206, 216}};
    return rgb(c[k][0], c[k][1], c[k][2]);
}
float chipThickness(float r) { return r * 0.17f; }

void goodIcon(int kind, float x, float y, float s, float alpha) {
    fit(art("icon_" + std::to_string(kind)), x, y, s * 0.9f, s * 0.9f, alpha);
}

// 一枚籌碼：先畫側面（下半圈往下延伸 h），再把正面的圖貼在上面
//   疊起來時從最下面一枚往上畫，上面的會蓋住下面的正面、只露出側面 → 看起來就是一疊
static void chipOne(float x, float yb, float r, int kind, float a) {
    const bool silver = kind == SILVER;
    const float h = chipThickness(r), yf = yb - h;
    ALLEGRO_COLOR base = goodColor(kind);
    // ---- 側面：圓柱的下半圈，左邊亮、右邊暗（光從左上來）----
    const int N = 32;
    ALLEGRO_VERTEX side[(N + 1) * 2];
    for (int i = 0; i <= N; ++i) {
        float t = PI * i / N, cx = x + r * std::cos(t), sy = r * std::sin(t);
        float lit = 0.55f + 0.3f * (0.5f - 0.5f * std::cos(t));   // 右邊（t=0）暗、左邊（t=π）亮
        ALLEGRO_COLOR c = silver ? mix(rgb(78, 84, 98), rgb(228, 232, 240), 0.5f - 0.5f * std::cos(t))
                                 : scale(base, lit);
        side[i * 2] = {cx, yf + sy, 0, 0, 0, withAlpha(c, a)};
        side[i * 2 + 1] = {cx, yb + sy, 0, 0, 0, withAlpha(scale(c, 0.85f), a)};
    }
    al_draw_prim(side, nullptr, nullptr, 0, (N + 1) * 2, ALLEGRO_PRIM_TRIANGLE_STRIP);
    if (silver) {   // 銀元的側面：細細的齒紋
        for (int i = 1; i < 44; ++i) {
            float t = PI * i / 44, cx = x + r * std::cos(t), sy = r * std::sin(t);
            al_draw_line(cx, yf + sy + 0.5f, cx, yb + sy - 0.3f, withAlpha(rgb(70, 76, 86), a * 0.55f), 1);
        }
    } else {        // 撲克籌碼的側面：六條嵌條（和正面的嵌條對齊）
        ALLEGRO_COLOR ins = withAlpha(kind == 0 ? rgb(150, 128, 96) : rgb(250, 246, 236), a);
        for (int k = 0; k < 6; ++k) {
            float t = PI / 6 + k * PI / 3;
            t = std::fmod(t, 2 * PI);
            if (t <= 0.15f || t >= PI - 0.15f) continue;   // 背面看不到
            float t1 = t - 0.13f, t2 = t + 0.13f;
            ALLEGRO_VERTEX q[4] = {{x + r * std::cos(t1), yf + r * std::sin(t1), 0, 0, 0, ins}, {x + r * std::cos(t2), yf + r * std::sin(t2), 0, 0, 0, ins},
                                   {x + r * std::cos(t2), yb + r * std::sin(t2), 0, 0, 0, ins}, {x + r * std::cos(t1), yb + r * std::sin(t1), 0, 0, 0, ins}};
            al_draw_prim(q, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_FAN);
        }
    }
    al_draw_arc(x, yb, r, 0.02f, PI - 0.04f, withAlpha(rgb(0, 0, 0), a * 0.25f), 1);   // 底緣
    image(art("chip_" + std::to_string(kind)), {x - r, yf - r, r * 2, r * 2}, a);
    if (silver) return;
    al_draw_filled_circle(x, yf, r * 0.46f, rgba(250, 244, 228, a));   // 中間的貼紙：貨物圖案
    al_draw_circle(x, yf, r * 0.46f, withAlpha(GILT, a * 0.9f), std::max(1.f, r * 0.03f));
    goodIcon(kind, x, yf, r * 0.82f, a);
}

void chip(float x, float y, float r, int kind, int count, float alpha) {
    for (int i = 0; i < std::max(1, count); ++i) chipOne(x, y - i * chipThickness(r), r, kind, alpha);
}

// ----- 卡片（設計尺寸 90 × 126，k = 放大倍率） -----
void card(const Rect& r, const ShopCard& c, float a) {
    if (c.empty()) return;
    float k = r.w / 90.f, rad = 6 * k;
    ALLEGRO_COLOR band = bandColor(c.bonus);
    float bandH = 28 * k;
    // 底：米色紙
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, rad, rad, withAlpha(CREAM, a));
    tableart::paper(r, a);
    // 中間：店面插畫（沒有放圖就畫剪影）
    // 中間：店面插畫
    float top = r.y + bandH + 2 * k, bottom = r.y + r.h - 4 * k;
    fit(art("bld_" + std::to_string(c.tier) + "_" + std::to_string(c.id % 3)), r.x + r.w / 2 + 6 * k, (top + bottom) / 2, r.w - 18 * k, bottom - top, a);
    // 上方色帶 = 這家店給的折扣
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + bandH, rad, rad, withAlpha(band, a));
    al_draw_filled_rectangle(r.x, r.y + bandH - rad, r.x + r.w, r.y + bandH, withAlpha(band, a));
    al_draw_line(r.x, r.y + bandH, r.x + r.w, r.y + bandH, withAlpha(GILT, a), std::max(1.f, 1.6f * k));
    // 聲望分數（左上角，大大的白字）
    if (c.points > 0)
        textOutlinedAt(FontCenter::get()[FontRole::Serif], withAlpha(rgb(255, 255, 255), a), withAlpha(rgb(40, 30, 20), a * 0.85f),
                       r.x + 15 * k, r.y + bandH / 2 + k, 1.2f * k, std::to_string(c.points));
    // 折扣的貨：右上角一枚籌碼（米色底圈，色帶上也看得清楚）
    float cx = r.x + r.w - 15 * k, cy = r.y + bandH / 2;
    al_draw_filled_circle(cx, cy, 12 * k, withAlpha(CREAM, a));
    chip(cx, cy + 1.5f * k, 10.5f * k, c.bonus, 1, a);
    // 價格（左下，由下往上排）：大圓 + 大數字
    ALLEGRO_FONT* f = FontCenter::get()[FontRole::SerifSmall];
    float cr = 11 * k;
    int row = 0;
    for (int g = GOODS - 1; g >= 0; --g) {
        if (c.cost[g] == 0) continue;
        float px = r.x + 15 * k, py = r.y + r.h - 15 * k - row * 24 * k;
        al_draw_filled_circle(px + 0.8f * k, py + 1.4f * k, cr + 1.5f * k, withAlpha(rgb(60, 40, 20), a * 0.3f));
        al_draw_filled_circle(px, py, cr + 1.5f * k, withAlpha(rgb(250, 244, 230), a));   // 白邊，壓在插畫上也分得開
        al_draw_filled_circle(px, py, cr, withAlpha(goodColor(g), a));
        al_draw_circle(px, py, cr, withAlpha(g == 0 ? rgb(150, 128, 96) : scale(goodColor(g), 0.6f), a), std::max(1.f, 1.2f * k));
        textAt(f, withAlpha(lightGood(g) ? rgb(50, 36, 22) : rgb(255, 255, 255), a), px, py, 1.0f * k, ALLEGRO_ALIGN_CENTRE, std::to_string(c.cost[g]));
        ++row;
    }
    // 右下角：等級的小菱形
    for (int i = 0; i <= c.tier; ++i) diamond(r.x + r.w - 9 * k - i * 7 * k, r.y + r.h - 9 * k, 3 * k, withAlpha(SEPIA, a * 0.7f));
    al_draw_rounded_rectangle(r.x + 0.5f, r.y + 0.5f, r.x + r.w - 0.5f, r.y + r.h - 0.5f, rad, rad, withAlpha(rgb(90, 70, 50), a * 0.45f), 1);
}

void cardBack(const Rect& r, int tier, float a) { image(art("back_" + std::to_string(tier)), r, a); }
void deck(const Rect& r, int tier, int count) {
    if (count <= 0) {   // 空了：只剩一個虛線框
        tableart::hairline(r, tableart::line(0.3f), 6 * r.w / 90.f);
        return;
    }
    int layers = std::min(8, (count + 2) / 3);
    float step = 1.3f * r.w / 90.f, rad = 6 * r.w / 90.f;
    for (int i = layers; i >= 1; --i) {   // 下面幾張的邊（往下錯開，看得出厚度）
        float y = r.y - (layers - i) * step;
        ALLEGRO_COLOR edge = i % 2 ? rgb(236, 228, 210) : rgb(214, 204, 184);
        al_draw_filled_rounded_rectangle(r.x, y, r.x + r.w, y + r.h, rad, rad, edge);
    }
    cardBack({r.x, r.y - layers * step, r.w, r.h}, tier);
}

// ----- 洋行大買家（設計尺寸 88 × 88） -----
void buyer(const Rect& r, const Buyer& b, float a) {
    float k = r.w / 88.f, rad = 5 * k;
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, rad, rad, withAlpha(rgb(238, 224, 192), a));
    tableart::paper(r, a);
    al_draw_rounded_rectangle(r.x + 4 * k, r.y + 4 * k, r.x + r.w - 4 * k, r.y + r.h - 4 * k, 3 * k, 3 * k, withAlpha(SEPIA, a * 0.55f), std::max(1.f, k));
    ALLEGRO_BITMAP* face = art("buyer_" + std::to_string(b.id % 5));   // 買家的頭像：右下角
    float h = 70 * k, w = h / aspect(face);
    image(face, {r.x + r.w - 5 * k - w, r.y + r.h - 4 * k - h, w, h}, a);
    // 聲望 3 分
    al_draw_filled_circle(r.x + r.w - 13 * k, r.y + 14 * k, 10 * k, withAlpha(rgb(70, 54, 40), a * 0.9f));   // 深色小圓底，壓在頭像上也清楚
    al_draw_circle(r.x + r.w - 13 * k, r.y + 14 * k, 10 * k, withAlpha(GILT, a), std::max(1.f, 1.2f * k));
    textOutlinedAt(FontCenter::get()[FontRole::Serif], withAlpha(rgb(255, 255, 255), a), withAlpha(rgb(40, 30, 20), a * 0.85f),
                   r.x + r.w - 13 * k, r.y + 15 * k, 1.0f * k, std::to_string(config::traderBuyer));   // 右上角（左邊一整排留給條件）
    // 條件：要湊齊的卡（小卡片 + 張數）
    ALLEGRO_FONT* f = FontCenter::get()[FontRole::SerifSmall];
    float bw = 19 * k, bh = 18 * k, gap = 2 * k;
    int row = 0, n = 0;
    for (int g = 0; g < GOODS; ++g) n += b.need[g] > 0;
    for (int g = 0; g < GOODS; ++g) {
        if (b.need[g] == 0) continue;
        float px = r.x + 7 * k, py = r.y + r.h - 6 * k - (n - row) * (bh + gap) + gap;
        al_draw_filled_rounded_rectangle(px + 0.8f * k, py + 1.2f * k, px + bw + 0.8f * k, py + bh + 1.2f * k, 2.5f * k, 2.5f * k, withAlpha(rgb(60, 40, 20), a * 0.25f));
        al_draw_filled_rounded_rectangle(px, py, px + bw, py + bh, 2.5f * k, 2.5f * k, withAlpha(bandColor(g), a));
        al_draw_rounded_rectangle(px, py, px + bw, py + bh, 2.5f * k, 2.5f * k, withAlpha(rgb(70, 54, 40), a * 0.5f), 1);
        textAt(f, withAlpha(lightGood(g) ? rgb(50, 36, 22) : rgb(255, 255, 255), a), px + bw / 2, py + bh / 2, 0.95f * k, ALLEGRO_ALIGN_CENTRE, std::to_string(b.need[g]));
        ++row;
    }
}

void background() { image(art("desk"), {0, 0, 1280, 720}); }
void paper(Rect r) {
    // 一張米色紙：軟影子 + 紙 + 細細的內框
    for (int i = 8; i >= 1; --i)
        al_draw_filled_rounded_rectangle(r.x + 5 - i, r.y + 8 - i, r.x + r.w + 5 + i, r.y + r.h + 8 + i, 10, 10, rgba(20, 12, 6, 0.04f));
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 8, 8, rgba(246, 238, 220, 0.95f));
    al_draw_rounded_rectangle(r.x + 7, r.y + 7, r.x + r.w - 7, r.y + r.h - 7, 5, 5, rgba(150, 110, 60, 0.4f), 1);
}

void mark(float x, float y, float size) {
    float r = size * 0.32f;
    chip(x - size * 0.28f, y + size * 0.3f, r, 1, 3);
    chip(x + size * 0.26f, y + size * 0.36f, r * 1.05f, SILVER);
}

}  // namespace traderart
