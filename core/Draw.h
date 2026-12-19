#ifndef CORE_DRAW_H
#define CORE_DRAW_H

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_primitives.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "Object.h"

struct Rect {
    float x, y, w, h;
    bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
};

// 共用的 2D 繪圖小工具
namespace gfx {
ALLEGRO_COLOR rgb(int r, int g, int b);
ALLEGRO_COLOR rgba(int r, int g, int b, float a);        // premultiplied alpha
ALLEGRO_COLOR withAlpha(ALLEGRO_COLOR c, float a);
ALLEGRO_COLOR mix(ALLEGRO_COLOR a, ALLEGRO_COLOR b, float t);
ALLEGRO_COLOR scale(ALLEGRO_COLOR c, float k);              // 變暗 / 變亮（不改 alpha）
float clampf(float v, float lo, float hi);
float easeOut(float t);
float easeOutBack(float t);
float frand();

void additive();
void normal();

void text(ALLEGRO_FONT* f, ALLEGRO_COLOR c, float x, float y, int flags, const std::string& s);
void textCentered(ALLEGRO_FONT* f, ALLEGRO_COLOR c, const Rect& r, const std::string& s);
void textOutlined(ALLEGRO_FONT* f, ALLEGRO_COLOR fill, ALLEGRO_COLOR line, float x, float y, int flags,
                  const std::string& s, float th);
std::vector<std::string> wrap(ALLEGRO_FONT* f, const std::string& s, float maxW);

// ---- 貼圖 ----
float aspect(ALLEGRO_BITMAP* b);                                                    // 高 / 寬
void image(ALLEGRO_BITMAP* b, const Rect& r, float alpha = 1, bool flip = false);   // 整張圖貼進 r
void imageTinted(ALLEGRO_BITMAP* b, const Rect& r, ALLEGRO_COLOR tint, bool flip = false);   // 同上，但先染色

// 暫時換座標：原點移到 (x, y)、轉 angle、放大 scale；離開大括號會自動換回來
struct Local {
    Local(float x, float y, float angle, float scale = 1);
    ~Local() { al_use_transform(&old); }
    ALLEGRO_TRANSFORM old;
};
float currentScale();   // 目前的座標放大了幾倍
}  // namespace gfx

// ----- 以下都是 Object 的子類別：各自覆寫 update / draw -----

// 按鈕（只管點擊；長什麼樣子由子類別的 draw 決定，例如 LineButton）
class Button : public Object {
public:
    Button(Rect r, std::string label, std::function<void()> onClick);
    bool handleClick(float x, float y);   // 點到就執行 onClick，回傳 true
    bool hovered() const;

    Rect rect;
    std::string label;
    bool selected = false;
    bool enabled = true;
    std::function<void()> onClick;
};

// 粒子：彩紙或星光
class Particle : public Object {
public:
    enum Kind { Confetti, Spark };
    Particle(float x, float y, float vx, float vy, ALLEGRO_COLOR c, Kind k, float life, float size);
    void update(double dt) override;
    void draw() override;

private:
    float x, y, vx, vy, rot, vr, life, size;
    ALLEGRO_COLOR color;
    Kind kind;
};

// 浮動文字：例如「+3」往上飄然後消失
class FloatingText : public Object {
public:
    FloatingText(float x, float y, std::string s, ALLEGRO_COLOR c, ALLEGRO_FONT* f, float life = 1.4f);
    void update(double dt) override;
    void draw() override;

private:
    float x, y, t = 0, life;
    std::string s;
    ALLEGRO_COLOR color;
    ALLEGRO_FONT* font;
};

// 一次產生一群粒子的小工具
void spawnConfetti(std::vector<std::unique_ptr<Object>>& out, float x, float y, int n, float power);
void spawnSparks(std::vector<std::unique_ptr<Object>>& out, float x, float y, int n, ALLEGRO_COLOR c);

#endif
