#include "CardArt.h"
#include "../core/ImageCenter.h"
#include <allegro5/allegro_primitives.h>
#include <cmath>
#include <string>
#include <vector>

namespace {
const float PI = 3.14159265f;
const int S = 2;                          // 先以 2 倍解析度繪製再縮小 → 邊緣平滑
const int HW = CardArt::TW * S;           // 480
const int HH = CardArt::TH * S;           // 672

struct RGB { int r, g, b; };
// 每個數字的專屬顏色（集中在這裡，想調色只要改這張表）
// 牌面底色 = 數字的辨識色，數字用黑色 → 底色都要夠亮，黑字才清楚
// 11 個顏色沿著色相環每隔約 30 度取一個；7 是黑底金字的特殊牌
const RGB PAL[13] = {
    {0, 0, 0},
    {236, 78, 72},    // 1  紅
    {248, 146, 52},   // 2  橘
    {250, 212, 64},   // 3  黃
    {170, 212, 72},   // 4  萊姆綠
    {72, 186, 112},   // 5  綠
    {64, 202, 200},   // 6  松石綠
    {232, 164, 20},   // 7  金（黑底特殊牌）
    {104, 176, 242},  // 8  天藍
    {130, 142, 236},  // 9  藍紫
    {184, 128, 226},  // 10 紫
    {236, 104, 184},  // 11 桃紅
    {248, 168, 180},  // 12 粉紅
};

ALLEGRO_COLOR rgb(int r, int g, int b) { return al_map_rgb(r, g, b); }

// 高解析度暫存圖 → 縮小成最終貼圖（含 mipmap，遠處的牌不會閃爍）
ALLEGRO_BITMAP* finalize(ALLEGRO_BITMAP* hi) {
    al_set_new_bitmap_flags(ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR | ALLEGRO_MIPMAP);
    ALLEGRO_BITMAP* out = al_create_bitmap(CardArt::TW, CardArt::TH);
    al_set_target_bitmap(out);
    al_clear_to_color(al_map_rgba(0, 0, 0, 0));
    al_draw_scaled_bitmap(hi, 0, 0, HW, HH, 0, 0, CardArt::TW, CardArt::TH, 0);
    al_destroy_bitmap(hi);
    return out;
}

ALLEGRO_BITMAP* beginHi() {
    al_set_new_bitmap_flags(ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
    ALLEGRO_BITMAP* hi = al_create_bitmap(HW, HH);
    al_set_target_bitmap(hi);
    al_clear_to_color(al_map_rgba(0, 0, 0, 0));
    return hi;
}

void cardStock() {
    al_draw_filled_rounded_rectangle(0, 0, HW, HH, 46, 46, rgb(252, 245, 228));
    al_draw_rounded_rectangle(5, 5, HW - 5, HH - 5, 42, 42, rgb(205, 186, 150), 3);
}

// 把圖片貼進圓角矩形（用三角扇，四個角才會是圓的）
void roundedImage(ALLEGRO_BITMAP* img, float x1, float y1, float x2, float y2, float r) {
    const float iw = (float)al_get_bitmap_width(img), ih = (float)al_get_bitmap_height(img);
    std::vector<ALLEGRO_VERTEX> vs;
    auto add = [&](float x, float y) {
        ALLEGRO_VERTEX v;
        v.x = x; v.y = y; v.z = 0;
        v.u = (x - x1) / (x2 - x1) * iw;
        v.v = (y - y1) / (y2 - y1) * ih;
        v.color = al_map_rgb_f(1, 1, 1);
        vs.push_back(v);
    };
    add((x1 + x2) / 2, (y1 + y2) / 2);
    const float cx[4] = {x2 - r, x1 + r, x1 + r, x2 - r}, cy[4] = {y2 - r, y2 - r, y1 + r, y1 + r};
    for (int c = 0; c < 4; ++c)
        for (int k = 0; k <= 12; ++k) {
            float a = (c + k / 12.f) * PI / 2;
            add(cx[c] + std::cos(a) * r, cy[c] + std::sin(a) * r);
        }
    add(x2, y2 - r);   // 回到起點，把扇形關起來
    al_draw_prim(vs.data(), nullptr, img, 0, (int)vs.size(), ALLEGRO_PRIM_TRIANGLE_FAN);
}
}  // namespace

ALLEGRO_COLOR CardArt::color(int v) {
    if (v < 1 || v > 12) v = 0;
    return rgb(PAL[v].r, PAL[v].g, PAL[v].b);
}

// 把數字的顏色調暗（k = 0～1，越大越暗）
ALLEGRO_COLOR CardArt::darker(int v, float k) {
    ALLEGRO_COLOR c = color(v);
    return al_map_rgb_f(c.r * (1 - k), c.g * (1 - k), c.b * (1 - k));
}

CardArt::~CardArt() { destroy(); }

void CardArt::destroy() {
    for (auto& f : faces) if (f) { al_destroy_bitmap(f); f = nullptr; }
    if (backBmp) { al_destroy_bitmap(backBmp); backBmp = nullptr; }
    if (glowBmp) { al_destroy_bitmap(glowBmp); glowBmp = nullptr; }
    if (dotBmp) { al_destroy_bitmap(dotBmp); dotBmp = nullptr; }
}

// 把插畫做成一張牌：米白色的卡紙 + 圓角的插畫，inset = 留多寬的白邊
static ALLEGRO_BITMAP* makeCard(const std::string& name, float inset, float radius) {
    ALLEGRO_BITMAP* img = ImageCenter::get().get("assets/trio/" + name + ".png");
    ALLEGRO_BITMAP* hi = beginHi();
    cardStock();
    roundedImage(img, inset, inset, HW - inset, HH - inset, radius);
    return finalize(hi);
}

void CardArt::build() {
    ALLEGRO_BITMAP* prevTarget = al_get_target_bitmap();
    int prevFlags = al_get_new_bitmap_flags();

    for (int v = 1; v <= 12; ++v) faces[v] = makeCard("face_" + std::to_string(v), 12, 38);
    backBmp = makeCard("card_back", 16, 34);

    // ---------------- 柔光貼圖 ----------------
    {
        al_set_new_bitmap_flags(ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
        const int gw = 128, gh = 176;
        glowBmp = al_create_bitmap(gw, gh);
        al_set_target_bitmap(glowBmp);
        al_lock_bitmap(glowBmp, ALLEGRO_PIXEL_FORMAT_ANY, ALLEGRO_LOCK_WRITEONLY);
        const float inner = 0.69f, rad = 0.12f;
        for (int y = 0; y < gh; ++y)
            for (int x = 0; x < gw; ++x) {
                float px = std::fabs((x + 0.5f) / gw * 2 - 1), py = std::fabs((y + 0.5f) / gh * 2 - 1);
                float qx = std::fmax(px - (inner - rad), 0.f), qy = std::fmax(py - (inner - rad), 0.f);
                float d = std::sqrt(qx * qx + qy * qy) - rad;
                float a = d <= 0 ? 1.f : std::fmax(0.f, 1 - d / (1 - inner));
                a = a * a;
                al_put_pixel(x, y, al_map_rgba_f(a, a, a, a));
            }
        al_unlock_bitmap(glowBmp);

        dotBmp = al_create_bitmap(64, 64);
        al_set_target_bitmap(dotBmp);
        al_lock_bitmap(dotBmp, ALLEGRO_PIXEL_FORMAT_ANY, ALLEGRO_LOCK_WRITEONLY);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float dx = (x + 0.5f) / 32 - 1, dy = (y + 0.5f) / 32 - 1;
                float a = std::fmax(0.f, 1 - std::sqrt(dx * dx + dy * dy));
                a = a * a;
                al_put_pixel(x, y, al_map_rgba_f(a, a, a, a));
            }
        al_unlock_bitmap(dotBmp);
    }

    al_set_new_bitmap_flags(prevFlags);
    al_set_target_bitmap(prevTarget);
}
