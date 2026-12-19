#include "AuctionArt.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"

using namespace gfx;

namespace {
const ALLEGRO_COLOR INK = {0.20f, 0.16f, 0.12f, 1};   // 支票上的墨色
const float PADDLE_H = 166;                           // 號碼牌的高度（握把底端在原點）
const float PADDLE_FACE_Y = 0.70f, PADDLE_FACE_R = 0.27f;   // 圓牌面的中心、半徑（佔高度的比例）

ALLEGRO_BITMAP* art(const std::string& name) { return ImageCenter::get().get("assets/auction/" + name + ".png"); }
}  // namespace

namespace auctionart {

ALLEGRO_FONT* font(int px, bool bold) {
    ALLEGRO_FONT* f = FontCenter::get().file(bold ? "assets/fonts/NotoSerifTC-Bold.otf" : "assets/fonts/NotoSerifTC-Regular.otf", px);
    return f ? f : FontCenter::get()[FontRole::HeadingBig];
}

// 依目前的縮放載入剛好大小的字型，字才不會糊
void text(float px, bool bold, ALLEGRO_COLOR c, float x, float y, int flags, const std::string& s) {
    float cur = std::max(0.01f, currentScale());
    int want = std::max(6, std::min(200, (int)std::lround(px * cur)));
    ALLEGRO_FONT* f = font(want, bold);
    float top = -(al_get_font_ascent(f) + al_get_font_descent(f)) * 0.5f - al_get_font_descent(f) * 0.15f;   // 字的中心對齊 y
    if (std::fabs(cur - 1) < 0.01f) {
        al_draw_text(f, c, std::round(x), std::round(y + top), flags, s.c_str());
        return;
    }
    Local l(x, y, 0, px / want);
    al_draw_text(f, c, 0, top, flags, s.c_str());
}

ALLEGRO_COLOR tierColor(int v) {
    static const int c[6][3] = {{132, 120, 104}, {150, 112, 74}, {92, 126, 150}, {70, 128, 96}, {170, 120, 60}, {196, 150, 50}};
    int t = std::max(0, std::min(5, (v - 1) / 5));
    return rgb(c[t][0], c[t][1], c[t][2]);
}

// ----- 卡片 -----
void deed(const Rect& r, int v, float alpha) {
    char name[16];
    std::snprintf(name, sizeof name, "deed_%02d", v);
    image(art(name), r, alpha);
}

void deedBack(const Rect& r, float alpha) { image(art("card_back"), r, alpha); }

// 小卡：左上角加一個看得清楚的號碼
void deedMini(const Rect& r, int v) {
    deed(r, v);
    float cr = r.w * 0.24f, cx = r.x + cr + 1, cy = r.y + cr + 1;
    al_draw_filled_circle(cx, cy, cr, rgb(250, 242, 222));
    al_draw_circle(cx, cy, cr, rgb(92, 64, 40), 1.2f);
    text(cr * 1.35f, true, rgb(70, 48, 30), cx, cy, ALLEGRO_ALIGN_CENTRE, std::to_string(v));
}

void cheque(const Rect& r, int amount, float alpha) {
    image(art("cheque"), r, alpha);
    float k = r.h / 80;
    ALLEGRO_COLOR ink = withAlpha(INK, alpha);
    text(30 * k, true, ink, r.x + r.w * 0.74f, r.y + r.h * 0.52f, ALLEGRO_ALIGN_RIGHT, std::to_string(amount));
    text(15 * k, false, ink, r.x + r.w * 0.76f, r.y + r.h * 0.56f, 0, "萬");
    if (amount == 0) {   // 0 元：蓋一個紅色的「跳票」章
        ALLEGRO_COLOR red = rgba(196, 52, 48, 0.85f * alpha);
        Local l(r.x + r.w * 0.38f, r.y + r.h * 0.55f, -0.22f);
        al_draw_rounded_rectangle(-24 * k, -12 * k, 24 * k, 12 * k, 3 * k, 3 * k, red, 2 * k);
        text(19 * k, true, red, 0, 0, ALLEGRO_ALIGN_CENTRE, "跳票");
    }
}

void chequeBack(const Rect& r, float alpha) { image(art("cheque"), r, alpha * 0.9f); }

// ----- 金幣、拍賣槌、號碼牌、講台 -----
void coin(float x, float y, float r, int count, float alpha) {
    ALLEGRO_BITMAP* b = art("coin");
    float h = r * 2 * aspect(b);
    for (int i = 0; i < count; ++i) image(b, {x - r, y - h - i * r * 0.22f, r * 2, h}, alpha);   // 一枚一枚往上疊
}

void gavel(float x, float y, float s, float angle) {
    Local l(x, y, angle, s);
    ALLEGRO_BITMAP* b = art("gavel");
    image(b, {-18, -16, 36, 36 * aspect(b)});
}

void paddle(float x, float y, float s, int amount, float tilt, float alpha, bool hint) {
    Local l(x, y, tilt, s);
    ALLEGRO_BITMAP* b = art("paddle");
    float w = PADDLE_H / aspect(b);
    image(b, {-w / 2, -PADDLE_H, w, PADDLE_H}, alpha);
    text(amount >= 10 ? 42 : 48, true, rgba(70, 48, 30, (hint ? 0.3f : 1) * alpha), 0, -PADDLE_H * PADDLE_FACE_Y, ALLEGRO_ALIGN_CENTRE,
         std::to_string(amount));
}

void paddleFace(float x, float y, float s, float tilt, float& fx, float& fy, float& fr) {
    float d = PADDLE_H * PADDLE_FACE_Y * s;
    fx = x + std::sin(tilt) * d;
    fy = y - std::cos(tilt) * d;
    fr = PADDLE_H * PADDLE_FACE_R * s;
}

float lecternHeight(float s) { return 130 * aspect(art("lectern")) * s; }

void lectern(float x, float y, float s) {
    float w = 130 * s, h = lecternHeight(s);
    image(art("lectern"), {x - w / 2, y - h, w, h});
}

void background() { image(art("hall"), {0, 0, 1280, 720}); }

// 標誌：小房子 + 拍賣槌
void mark(float x, float y, float size) {
    float k = size / 54;
    ALLEGRO_COLOR c = rgb(52, 70, 92);
    al_draw_filled_triangle(x - 18 * k, y + 6 * k, x + 18 * k, y + 6 * k, x, y - 12 * k, c);
    al_draw_filled_rectangle(x - 12 * k, y + 6 * k, x + 12 * k, y + 26 * k, c);
    al_draw_filled_rectangle(x - 3.5f * k, y + 14 * k, x + 3.5f * k, y + 26 * k, rgb(214, 178, 104));
    gavel(x + 20 * k, y + 12 * k, 0.55f * k, -0.7f);
}

}  // namespace auctionart