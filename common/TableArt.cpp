#include "TableArt.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"

using namespace gfx;

namespace {
const int SH_DIV = 4;   // 陰影圖層縮小倍數（越大越模糊）

// ---- 雜訊：用來產生紙紋和牆面 ----
float hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65535.f;
}
float smooth(float t) { return t * t * (3 - 2 * t); }
float vnoise(float x, float y) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = smooth(x - xi), fy = smooth(y - yi);
    float a = hash2(xi, yi), b = hash2(xi + 1, yi), c = hash2(xi, yi + 1), d = hash2(xi + 1, yi + 1);
    float top = a + (b - a) * fx, bot = c + (d - c) * fx;
    return top + (bot - top) * fy;
}
float fbm(float x, float y) {
    float s = 0, amp = 0.5f;
    for (int i = 0; i < 4; ++i, x *= 2.03f, y *= 2.03f, amp *= 0.5f) s += vnoise(x, y) * amp;
    return s;
}

// 建立一張記憶體點陣圖、逐點填色，最後轉成顯示卡上的圖（畫起來快）
template <class F>
ALLEGRO_BITMAP* makeTexture(int w, int h, F pixel) {
    int oldFlags = al_get_new_bitmap_flags();
    al_set_new_bitmap_flags(ALLEGRO_MEMORY_BITMAP);
    ALLEGRO_BITMAP* mem = al_create_bitmap(w, h);
    ALLEGRO_LOCKED_REGION* lr = al_lock_bitmap(mem, ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE, ALLEGRO_LOCK_WRITEONLY);
    for (int y = 0; y < h; ++y) {
        uint8_t* row = (uint8_t*)lr->data + y * lr->pitch;
        for (int x = 0; x < w; ++x) {
            float r, g, b, a;
            pixel(x, y, r, g, b, a);
            row[x * 4 + 0] = (uint8_t)std::clamp(r * a * 255.f, 0.f, 255.f);   // premultiplied alpha
            row[x * 4 + 1] = (uint8_t)std::clamp(g * a * 255.f, 0.f, 255.f);
            row[x * 4 + 2] = (uint8_t)std::clamp(b * a * 255.f, 0.f, 255.f);
            row[x * 4 + 3] = (uint8_t)std::clamp(a * 255.f, 0.f, 255.f);
        }
    }
    al_unlock_bitmap(mem);
    al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
    ALLEGRO_BITMAP* vid = al_clone_bitmap(mem);
    al_destroy_bitmap(mem);
    al_set_new_bitmap_flags(oldFlags);
    return vid;
}
}  // namespace

namespace tableart {

ALLEGRO_COLOR textMain() { return rgb(50, 37, 28); }
ALLEGRO_COLOR textSub() { return rgb(94, 75, 57); }
ALLEGRO_COLOR line(float a) { return rgba(62, 48, 38, a); }
ALLEGRO_COLOR brass() { return rgb(166, 120, 58); }
ALLEGRO_COLOR ink() { return rgb(52, 44, 38); }
ALLEGRO_COLOR warn() { return rgb(178, 72, 52); }
ALLEGRO_COLOR indigo() { return rgb(38, 52, 84); }
ALLEGRO_COLOR washi(float a) { return rgba(248, 244, 234, a); }

void buildTextures() {
    auto& ic = ImageCenter::get();
    if (ic.find("ws:paper")) return;
    const int W = DataCenter::W, H = DataCenter::H;

    // ---- 紙紋：疊在卡片上的細小纖維 ----
    ic.put("ws:paper", makeTexture(128, 128, [&](int x, int y, float& r, float& g, float& b, float& a) {
        float v = hash2(x * 7, y * 13) * 0.6f + fbm(x * 0.15f, y * 0.15f) * 0.4f;
        r = v; g = v * 0.96f; b = v * 0.9f;
        a = 0.07f;
    }));

    // ---- 合集的牆：暖白灰泥，左上方一盞燈 ----
    ic.put("hub:wall", makeTexture(W, H, [&](int x, int y, float& r, float& g, float& b, float& a) {
        float v = 1.f + (fbm(x * 0.01f, y * 0.01f) - 0.5f) * 0.05f + (hash2(x, y) - 0.5f) * 0.025f;
        float dx = (x - 300.f) / 1100.f, dy = (y + 80.f) / 800.f;
        float light = 1.03f - 0.13f * (dx * dx + dy * dy);
        r = 0.925f * v * light; g = 0.895f * v * light; b = 0.845f * v * light;
        a = 1;
    }));

    int oldFlags = al_get_new_bitmap_flags();
    al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
    ic.put("ws:shadow", al_create_bitmap(W / SH_DIV, H / SH_DIV));
    al_set_new_bitmap_flags(oldFlags);
}

void paper(const Rect& r, float alpha) {
    ALLEGRO_BITMAP* p = ImageCenter::get().find("ws:paper");
    float in = std::min(4.f, r.w * 0.04f);
    al_draw_tinted_scaled_bitmap(p, al_map_rgba_f(alpha, alpha, alpha, alpha), 0, 0, 128, 128, r.x + in, r.y + in,
                                 r.w - 2 * in, r.h - 2 * in, 0);
}

void hairline(const Rect& r, ALLEGRO_COLOR c, float rad) {
    al_draw_rounded_rectangle(r.x + 0.5f, r.y + 0.5f, r.x + r.w - 0.5f, r.y + r.h - 0.5f, rad, rad, c, 1);
}

static ALLEGRO_COLOR accentColor = {0.15f, 0.2f, 0.33f, 1};
void setAccent(ALLEGRO_COLOR c) { accentColor = c; }
ALLEGRO_COLOR accent() { return accentColor; }

void sheetPanel(const Rect& r) {
    const float rad = 14, th = 6;   // th：下緣看得到的厚度
    for (int i = 9; i >= 1; --i)
        al_draw_filled_rounded_rectangle(r.x + 4 - i, r.y + 12 - i, r.x + r.w + 4 + i, r.y + r.h + th + 6 + i, rad + i, rad + i, rgba(30, 18, 8, 0.035f));
    al_draw_filled_rounded_rectangle(r.x, r.y + th, r.x + r.w, r.y + r.h + th, rad, rad, rgb(176, 142, 102));
    al_draw_rounded_rectangle(r.x, r.y + th, r.x + r.w, r.y + r.h + th, rad, rad, rgb(92, 64, 42), 2);
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, rad, rad, rgb(253, 247, 233));
    al_draw_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, rad, rad, rgb(92, 64, 42), 2);
    al_draw_rounded_rectangle(r.x + 8, r.y + 8, r.x + r.w - 8, r.y + r.h - 8, rad - 6, rad - 6, rgba(166, 120, 58, 0.45f), 1.5f);
}

void button(const Rect& r, const std::string& label, bool hover, bool filled, bool enabled, bool small) {
    const float rad = std::min(10.f, r.h * 0.28f), th = small ? 3.f : 4.f, lift = hover && enabled ? 1.5f : 0.f;
    const ALLEGRO_COLOR base = filled ? accentColor : rgb(255, 250, 238);
    const ALLEGRO_COLOR face = !enabled ? mix(base, rgb(214, 204, 188), 0.6f) : hover ? mix(base, filled ? rgb(255, 255, 255) : rgb(246, 222, 172), filled ? 0.14f : 0.6f) : base;
    const ALLEGRO_COLOR side = filled ? scale(accentColor, 0.55f) : rgb(198, 168, 128);
    const ALLEGRO_COLOR edge = enabled ? (filled ? scale(accentColor, 0.45f) : rgb(104, 76, 50)) : rgb(150, 134, 116);
    const float y1 = r.y - lift, y2 = r.y + r.h - th - lift;   // 按鈕正面；下面 th 是側面
    al_draw_filled_rounded_rectangle(r.x + 1, r.y + 3, r.x + r.w + 2, r.y + r.h + 3, rad, rad, rgba(30, 18, 8, 0.2f));
    al_draw_filled_rounded_rectangle(r.x, y1 + th, r.x + r.w, r.y + r.h, rad, rad, side);
    al_draw_rounded_rectangle(r.x, y1 + th, r.x + r.w, r.y + r.h, rad, rad, edge, 1.5f);
    al_draw_filled_rounded_rectangle(r.x, y1, r.x + r.w, y2, rad, rad, face);
    al_draw_rounded_rectangle(r.x, y1, r.x + r.w, y2, rad, rad, edge, 1.5f);
    al_draw_line(r.x + rad, y1 + 2, r.x + r.w - rad, y1 + 2, rgba(255, 255, 255, filled ? 0.28f : 0.9f), 1.2f);   // 上緣受光
    ALLEGRO_FONT* f = FontCenter::get()[small ? FontRole::ButtonSmall : FontRole::Heading];
    ALLEGRO_COLOR tc = filled ? rgb(255, 250, 238) : textMain();
    al_draw_text(f, withAlpha(tc, enabled ? 1.f : 0.5f), r.cx(), (y1 + y2) / 2 - al_get_font_line_height(f) / 2.f - 1, ALLEGRO_ALIGN_CENTRE, label.c_str());
}

void blockMark(float x, float y, float size, ALLEGRO_COLOR c) {
    float gap = size * 0.1f, cell = (size - gap) / 2, rad = size * 0.06f, th = std::max(1.5f, size * 0.05f);
    auto at = [&](int cx, int cy, bool solid) {
        float x0 = x + cx * (cell + gap), y0 = y + cy * (cell + gap);
        if (solid) al_draw_filled_rounded_rectangle(x0, y0, x0 + cell, y0 + cell, rad, rad, c);
        else al_draw_rounded_rectangle(x0 + th / 2, y0 + th / 2, x0 + cell - th / 2, y0 + cell - th / 2, rad, rad, c, th);
    };
    at(0, 0, true);
    at(0, 1, true);
    at(1, 1, true);
    at(1, 0, false);
}

void arrow(float x1, float y1, float x2, float y2, ALLEGRO_COLOR c) {
    al_draw_line(x1, y1, x2, y2, c, 1.2f);
    float a = std::atan2(y2 - y1, x2 - x1), L = 8;
    al_draw_line(x2, y2, x2 - L * std::cos(a - 0.45f), y2 - L * std::sin(a - 0.45f), c, 1.2f);
    al_draw_line(x2, y2, x2 - L * std::cos(a + 0.45f), y2 - L * std::sin(a + 0.45f), c, 1.2f);
}

void spaced(ALLEGRO_FONT* f, ALLEGRO_COLOR c, float x, float y, int align, const std::string& s, float spacing) {
    // 逐字畫，每個字之間多留 spacing（支援中文：用 ALLEGRO_USTR 逐個 UTF-8 字元處理）
    ALLEGRO_USTR* us = al_ustr_new(s.c_str());
    std::vector<ALLEGRO_USTR*> chars;
    int pos = 0, start = 0;
    while (al_ustr_get_next(us, &pos) >= 0) {
        chars.push_back(al_ustr_dup_substr(us, start, pos));
        start = pos;
    }
    float total = 0;
    for (auto* ch : chars) total += al_get_ustr_width(f, ch);
    if (!chars.empty()) total += spacing * (chars.size() - 1);
    float cx = align == ALLEGRO_ALIGN_CENTRE ? x - total / 2 : (align == ALLEGRO_ALIGN_RIGHT ? x - total : x);
    for (auto* ch : chars) {
        al_draw_ustr(f, c, cx, y, 0, ch);
        cx += al_get_ustr_width(f, ch) + spacing;
        al_ustr_free(ch);
    }
    al_ustr_free(us);
}

void ShadowLayer::begin() {
    ALLEGRO_BITMAP* bmp = ImageCenter::get().find("ws:shadow");
    prev = al_get_target_bitmap();
    al_set_target_bitmap(bmp);
    al_clear_to_color(al_map_rgba(0, 0, 0, 0));
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_scale_transform(&t, 1.f / SH_DIV, 1.f / SH_DIV);
    al_use_transform(&t);
}

void ShadowLayer::end(float alpha) {
    ALLEGRO_BITMAP* bmp = ImageCenter::get().find("ws:shadow");
    al_set_target_bitmap(prev);
    alpha *= 0.62f;   // 淺色桌面上影子要淡，才不會髒
    ALLEGRO_COLOR tint = al_map_rgba_f(alpha, alpha, alpha, alpha);
    float w = (float)al_get_bitmap_width(bmp), h = (float)al_get_bitmap_height(bmp);
    al_draw_tinted_scaled_bitmap(bmp, tint, 0, 0, w, h, 0, 0, w * SH_DIV, h * SH_DIV, 0);
}

}  // namespace tableart

// LineButton：畫法交給 tableart::button（規則書的翻頁按鈕也用同一個）
void LineButton::draw() { tableart::button(rect, label, hovered(), selected || primary, enabled, small); }
