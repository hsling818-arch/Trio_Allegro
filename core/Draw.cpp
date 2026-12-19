#include "Draw.h"
#include <cmath>
#include <cstdlib>
#include "DataCenter.h"
#include "FontCenter.h"
#include "ImageCenter.h"

namespace gfx {
ALLEGRO_COLOR rgb(int r, int g, int b) { return al_map_rgb(r, g, b); }
ALLEGRO_COLOR rgba(int r, int g, int b, float a) { return al_map_rgba_f(r / 255.f * a, g / 255.f * a, b / 255.f * a, a); }
ALLEGRO_COLOR withAlpha(ALLEGRO_COLOR c, float a) { return al_map_rgba_f(c.r * a, c.g * a, c.b * a, c.a * a); }
ALLEGRO_COLOR mix(ALLEGRO_COLOR a, ALLEGRO_COLOR b, float t) {
    return al_map_rgba_f(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}
ALLEGRO_COLOR scale(ALLEGRO_COLOR c, float k) {
    return al_map_rgba_f(std::fmin(c.r * k, c.a), std::fmin(c.g * k, c.a), std::fmin(c.b * k, c.a), c.a);
}
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float easeOut(float t) { t = clampf(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }
float easeOutBack(float t) {
    t = clampf(t, 0, 1);
    const float c1 = 1.70158f, c3 = c1 + 1;
    return 1 + c3 * std::pow(t - 1, 3.f) + c1 * std::pow(t - 1, 2.f);
}
float frand() { return rand() / (float)RAND_MAX; }

void additive() { al_set_blender(ALLEGRO_ADD, ALLEGRO_ONE, ALLEGRO_ONE); }
void normal() { al_set_blender(ALLEGRO_ADD, ALLEGRO_ONE, ALLEGRO_INVERSE_ALPHA); }

void text(ALLEGRO_FONT* f, ALLEGRO_COLOR c, float x, float y, int flags, const std::string& s) {
    al_draw_text(f, c, x, y, flags, s.c_str());
}

void textCentered(ALLEGRO_FONT* f, ALLEGRO_COLOR c, const Rect& r, const std::string& s) {
    al_draw_text(f, c, r.cx(), r.cy() - al_get_font_line_height(f) / 2.f, ALLEGRO_ALIGN_CENTRE, s.c_str());
}

void textOutlined(ALLEGRO_FONT* f, ALLEGRO_COLOR fill, ALLEGRO_COLOR line, float x, float y, int flags,
                  const std::string& s, float th) {
    for (int k = 0; k < 12; ++k) {
        float a = k * 3.14159265f / 6;
        al_draw_text(f, line, x + std::cos(a) * th, y + std::sin(a) * th, flags, s.c_str());
    }
    al_draw_text(f, fill, x, y, flags, s.c_str());
}

// 以 UTF-8 字元為單位自動換行（中文沒有空白，所以要一個字一個字量）
std::vector<std::string> wrap(ALLEGRO_FONT* f, const std::string& s, float maxW) {
    std::vector<std::string> out;
    std::string line;
    ALLEGRO_USTR* u = al_ustr_new(s.c_str());
    int pos = 0;
    while (true) {
        int start = pos;
        int32_t cp = al_ustr_get_next(u, &pos);
        if (cp < 0) break;
        std::string ch = s.substr(start, pos - start);
        if (ch == "\n") { out.push_back(line); line.clear(); continue; }
        std::string test = line + ch;
        static const std::string NO_HEAD = "，。、；：！？）」』";   // 這些標點不能放在行首，寧可讓這一行多出一個字
        bool hang = ch.size() > 1 && NO_HEAD.find(ch) != std::string::npos;
        if (!line.empty() && !hang && al_get_text_width(f, test.c_str()) > maxW) {
            out.push_back(line);
            line = (ch == " ") ? "" : ch;
        } else {
            line = test;
        }
    }
    al_ustr_free(u);
    if (!line.empty()) out.push_back(line);
    return out;
}

float aspect(ALLEGRO_BITMAP* b) { return (float)al_get_bitmap_height(b) / al_get_bitmap_width(b); }

void imageTinted(ALLEGRO_BITMAP* b, const Rect& r, ALLEGRO_COLOR tint, bool flip) {
    al_draw_tinted_scaled_bitmap(b, tint, 0, 0, al_get_bitmap_width(b), al_get_bitmap_height(b), r.x, r.y, r.w, r.h,
                                 flip ? ALLEGRO_FLIP_HORIZONTAL : 0);
}

void image(ALLEGRO_BITMAP* b, const Rect& r, float alpha, bool flip) {
    imageTinted(b, r, al_map_rgba_f(alpha, alpha, alpha, alpha), flip);
}

Local::Local(float x, float y, float angle, float scale) {
    al_copy_transform(&old, al_get_current_transform());
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_scale_transform(&t, scale, scale);
    al_rotate_transform(&t, angle);
    al_translate_transform(&t, x, y);
    al_compose_transform(&t, &old);
    al_use_transform(&t);
}

float currentScale() {
    const ALLEGRO_TRANSFORM* t = al_get_current_transform();
    return std::sqrt(std::fabs(t->m[0][0] * t->m[1][1] - t->m[0][1] * t->m[1][0]));
}
}  // namespace gfx

using namespace gfx;

// ----- Button -----
Button::Button(Rect r, std::string l, std::function<void()> cb) : rect(r), label(std::move(l)), onClick(std::move(cb)) {}

bool Button::hovered() const {
    auto& dc = DataCenter::get();
    return enabled && rect.contains(dc.mouseX, dc.mouseY);
}

bool Button::handleClick(float x, float y) {
    if (!enabled || !rect.contains(x, y)) return false;
    if (onClick) onClick();
    return true;
}

// ----- Particle -----
static ALLEGRO_BITMAP* softDot() {
    ALLEGRO_BITMAP* b = ImageCenter::get().find("fx:dot");
    if (b) return b;
    ALLEGRO_BITMAP* prev = al_get_target_bitmap();
    b = al_create_bitmap(64, 64);
    al_set_target_bitmap(b);
    al_lock_bitmap(b, ALLEGRO_PIXEL_FORMAT_ANY, ALLEGRO_LOCK_WRITEONLY);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            float dx = (x + 0.5f) / 32 - 1, dy = (y + 0.5f) / 32 - 1;
            float a = std::fmax(0.f, 1 - std::sqrt(dx * dx + dy * dy));
            a *= a;
            al_put_pixel(x, y, al_map_rgba_f(a, a, a, a));
        }
    al_unlock_bitmap(b);
    al_set_target_bitmap(prev);
    ImageCenter::get().put("fx:dot", b);
    return b;
}

Particle::Particle(float x_, float y_, float vx_, float vy_, ALLEGRO_COLOR c, Kind k, float life_, float size_)
    : x(x_), y(y_), vx(vx_), vy(vy_), rot(frand() * 6.28f), vr((frand() - 0.5f) * 14), life(life_),
      size(size_), color(c), kind(k) {}

void Particle::update(double dt) {
    float d = (float)dt;
    life -= d;
    if (life <= 0) { kill(); return; }
    if (kind == Confetti) {
        vy += 520 * d;
        vx *= 1 - 1.6f * d;
        vy *= 1 - 1.2f * d;
    } else {
        vx *= 1 - 3.f * d;
        vy *= 1 - 3.f * d;
    }
    x += vx * d;
    y += vy * d;
    rot += vr * d;
}

void Particle::draw() {
    float a = clampf(life / 0.5f, 0, 1);
    if (kind == Confetti) {
        float c = std::cos(rot), s = std::sin(rot);
        float hw = size * 0.5f * (0.25f + 0.75f * std::fabs(std::cos(rot * 1.7f))), hh = size * 0.32f;
        float xs[4] = {-hw, hw, hw, -hw}, ys[4] = {-hh, -hh, hh, hh}, X[4], Y[4];
        for (int i = 0; i < 4; ++i) { X[i] = x + xs[i] * c - ys[i] * s; Y[i] = y + xs[i] * s + ys[i] * c; }
        ALLEGRO_COLOR col = withAlpha(color, a);
        al_draw_filled_triangle(X[0], Y[0], X[1], Y[1], X[2], Y[2], col);
        al_draw_filled_triangle(X[0], Y[0], X[2], Y[2], X[3], Y[3], col);
    } else {
        additive();
        float s = size * (0.5f + 0.5f * a);
        ALLEGRO_COLOR col = al_map_rgba_f(color.r * a, color.g * a, color.b * a, 0);
        al_draw_tinted_scaled_bitmap(softDot(), col, 0, 0, 64, 64, x - s, y - s, s * 2, s * 2, 0);
        al_draw_line(x - s * 0.8f, y, x + s * 0.8f, y, col, 1.5f);
        al_draw_line(x, y - s * 0.8f, x, y + s * 0.8f, col, 1.5f);
        normal();
    }
}

// ----- FloatingText -----
FloatingText::FloatingText(float x_, float y_, std::string s_, ALLEGRO_COLOR c, ALLEGRO_FONT* f, float life_)
    : x(x_), y(y_), life(life_), s(std::move(s_)), color(c), font(f) {}

void FloatingText::update(double dt) {
    t += (float)dt;
    if (t >= life) kill();
}

void FloatingText::draw() {
    float p = t / life;
    float a = clampf((1 - p) / 0.3f, 0, 1);
    float sc = 0.6f + 0.4f * easeOutBack(t / 0.3f);
    ALLEGRO_TRANSFORM tr, id;
    al_identity_transform(&tr);
    al_scale_transform(&tr, sc, sc);
    al_translate_transform(&tr, x, y - 50 * easeOut(p));
    al_use_transform(&tr);
    textOutlined(font, withAlpha(color, a), rgba(10, 8, 20, a), 0, -al_get_font_line_height(font) / 2.f, ALLEGRO_ALIGN_CENTRE, s, 3);
    al_identity_transform(&id);
    al_use_transform(&id);
}

void spawnConfetti(std::vector<std::unique_ptr<Object>>& out, float x, float y, int n, float power) {
    static const int pal[8][3] = {{228, 46, 72}, {250, 128, 28}, {244, 194, 30}, {126, 194, 48},
                                  {18, 168, 178}, {44, 146, 236}, {142, 76, 212}, {214, 58, 172}};
    for (int i = 0; i < n; ++i) {
        float a = -1.5708f + (frand() - 0.5f) * 2.2f;
        float sp = (250 + frand() * 550) * power;
        const int* c = pal[rand() % 8];
        out.push_back(std::make_unique<Particle>(x, y, std::cos(a) * sp, std::sin(a) * sp, rgb(c[0], c[1], c[2]),
                                                 Particle::Confetti, 1.6f + frand() * 1.4f, 7 + frand() * 6));
    }
}

void spawnSparks(std::vector<std::unique_ptr<Object>>& out, float x, float y, int n, ALLEGRO_COLOR c) {
    for (int i = 0; i < n; ++i) {
        float a = frand() * 6.28f, sp = 60 + frand() * 260;
        out.push_back(std::make_unique<Particle>(x, y, std::cos(a) * sp, std::sin(a) * sp, mix(c, rgb(255, 255, 255), 0.4f),
                                                 Particle::Spark, 0.5f + frand() * 0.5f, 10 + frand() * 16));
    }
}
