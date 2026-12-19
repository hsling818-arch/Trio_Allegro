#include "TurtleArt.h"
#include <algorithm>
#include <cmath>
#include "../core/Config.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"

using namespace gfx;

namespace {
const float PI = 3.14159265f;
const ALLEGRO_COLOR WHITE = {1, 1, 1, 1};
const ALLEGRO_COLOR CREAM = {1, 0.98f, 0.925f, 1};

ALLEGRO_BITMAP* art(const std::string& name) { return ImageCenter::get().get("assets/turtle/" + name + ".png"); }

// 不規則的圓（石頭的影子）：半徑用正弦波微微起伏，seed 決定形狀
void blob(float cx, float cy, float rx, float ry, unsigned seed, float wobble, ALLEGRO_COLOR center, ALLEGRO_COLOR edge) {
    const int N = 28;
    float p1 = (seed % 97) * 0.37f, p2 = (seed % 89) * 0.61f;
    ALLEGRO_VERTEX v[N + 2];
    v[0] = {cx - rx * 0.22f, cy - ry * 0.28f, 0, 0, 0, center};
    for (int i = 0; i <= N; ++i) {
        float a = 2 * PI * (i % N) / N;
        float k = 1 + wobble * (0.6f * std::sin(2 * a + p1) + 0.4f * std::sin(3 * a + p2));
        v[i + 1] = {cx + rx * k * std::cos(a), cy + ry * k * std::sin(a), 0, 0, 0, edge};
    }
    al_draw_prim(v, nullptr, nullptr, 0, N + 2, ALLEGRO_PRIM_TRIANGLE_FAN);
}

// 獎牌：圓牌 + 下面兩條緞帶（金 = 第一、銀 = 第二）
void medal(float x, float y, float r, bool gold) {
    ALLEGRO_COLOR rib = gold ? rgb(196, 64, 52) : rgb(70, 96, 150);
    al_draw_filled_triangle(x - r * 0.75f, y, x - r * 0.05f, y, x - r * 0.85f, y + r * 1.55f, rib);
    al_draw_filled_triangle(x + r * 0.75f, y, x + r * 0.05f, y, x + r * 0.85f, y + r * 1.55f, rib);
    ALLEGRO_COLOR face = gold ? rgb(238, 196, 88) : rgb(214, 218, 222), rim = gold ? rgb(178, 132, 46) : rgb(140, 146, 154);
    al_draw_filled_circle(x, y + r * 0.1f, r, rim);
    al_draw_filled_circle(x, y, r, face);
    al_draw_circle(x, y, r * 0.78f, withAlpha(rim, 0.6f), std::max(1.f, r * 0.07f));
    al_draw_arc(x, y, r * 0.86f, -PI * 0.9f, PI * 0.45f, rgba(255, 255, 255, 0.55f), std::max(1.f, r * 0.1f));
}

void centeredText(FontRole role, ALLEGRO_COLOR c, float x, float y, const std::string& s) {
    ALLEGRO_FONT* f = FontCenter::get()[role];
    al_draw_text(f, c, x, y - al_get_font_line_height(f) / 2.f - 1, ALLEGRO_ALIGN_CENTRE, s.c_str());
}
}  // namespace

namespace turtleart {

ALLEGRO_COLOR color(int c) {
    static const ALLEGRO_COLOR k[5] = {rgb(222, 86, 62), rgb(236, 184, 52), rgb(104, 166, 76), rgb(58, 108, 196), rgb(140, 94, 180)};
    return k[(c % 5 + 5) % 5];
}

// 玩家的顏色：避開 5 隻烏龜的紅黃綠藍紫，才不會把「誰的卡」和「押哪隻」搞混
ALLEGRO_COLOR playerColor(int p) {
    static const ALLEGRO_COLOR k[4] = {rgb(58, 52, 60), rgb(26, 122, 124), rgb(204, 88, 128), rgb(112, 122, 142)};   // 墨、青、梅紅、石灰
    return k[(p % 4 + 4) % 4];
}
const char* playerSeal(int p) {
    static const char* k[4] = {"你", "1", "2", "3"};
    return k[(p % 4 + 4) % 4];
}

// ----- 烏龜 -----
float stackStep(float s) { return 17 * s; }

// 一隻烏龜的圖（或牠的一個圖層）：頭朝右，殼的中心在圖的 40% 處
static void turtleImage(const std::string& name, float x, float y, float s, bool faceLeft, float alpha = 1) {
    ALLEGRO_BITMAP* b = art(name);
    float w = 64 * s, h = w * aspect(b);
    image(b, {faceLeft ? x - 0.6f * w : x - 0.4f * w, y + s - h, w, h}, alpha, faceLeft);
}

void turtle(float x, float y, float s, int c, bool faceLeft, float alpha) {
    turtleImage("turtle_" + std::to_string(c), x, y, s, faceLeft, alpha);
}

// 一疊烏龜。上面的烏龜要騎在殼上，所以拆成兩層：
//   遠側的腳（_far）先畫，被下面那隻的殼擋住；身體和近側的腳（_body）後畫
void turtleStack(float x, float y, float s, const std::vector<int>& ids, bool faceLeft) {
    const int n = (int)ids.size();
    for (int i = 0; i < n; ++i) {
        float yi = y - i * stackStep(s);
        if (i + 1 < n) turtleImage("turtle_" + std::to_string(ids[i + 1]) + "_far", x, yi - stackStep(s), s, faceLeft);
        if (i == 0) {   // 最下面那隻：整隻畫
            turtle(x, y, s, ids[0], faceLeft);
            continue;
        }
        float dir = faceLeft ? -1.f : 1.f;   // 肚子壓在下面那隻殼上的陰影
        for (int k = 3; k >= 1; --k)
            al_draw_filled_ellipse(x - dir * s, yi - 7.5f * s, (10 + k * 1.6f) * s, (1.2f + k * 0.9f) * s, rgba(20, 16, 40, 0.14f));
        turtleImage("turtle_" + std::to_string(ids[i]) + "_body", x, yi, s, faceLeft);
    }
}

void turtleShadow(float x, float y, float s) {
    al_draw_filled_ellipse(x + 3 * s, y + 1 * s, 25 * s, 6 * s, rgb(0, 0, 0));
}

// ----- 骰子與骰筒 -----
void die(float x, float y, float d, int c, int pips) {
    ALLEGRO_BITMAP* b = art("die");
    float w = d * 1.18f, h = w * aspect(b);
    al_draw_filled_ellipse(x + d * 0.62f, y + d * 1.02f, d * 0.62f, d * 0.16f, rgba(8, 40, 44, 0.3f));   // 影子
    imageTinted(b, {x - d * 0.06f, y + d * 1.04f - h, w, h}, mix(color(c), WHITE, 0.25f));               // 染上烏龜的顏色
    // 點數：木骰的正面往右下斜，點也要跟著斜
    ALLEGRO_COLOR pip = c == 1 ? rgb(60, 44, 30) : rgb(255, 250, 238);
    float r = d * 0.1f, fx = x - d * 0.03f, fy = y + d * 0.16f, fw = d * 0.66f, fh = d * 0.8f, skew = d * 0.17f;
    auto dot = [&](float u, float v) {
        float px = fx + fw * u, py = fy + fh * v + skew * (u - 0.5f);
        al_draw_filled_circle(px, py + r * 0.35f, r, rgba(0, 0, 0, 0.2f));
        al_draw_filled_circle(px, py, r, pip);
    };
    if (pips == 1 || pips == 3) dot(0.5f, 0.5f);
    if (pips >= 2) { dot(0.25f, 0.25f); dot(0.75f, 0.75f); }
}

void shaker(float x, float y, float s, float tilt, const std::vector<int>& inside) {
    Local l(x, y, tilt, s);   // 底部中心變成 (0, 0)
    ALLEGRO_BITMAP* b = art("shaker");
    const float w = 74, h = w * aspect(b);
    al_draw_filled_ellipse(10, -2, w * 0.34f, 7, rgba(8, 40, 44, 0.3f));
    image(b, {-w / 2, -h, w, h});
    const int n = (int)inside.size();
    for (int k = 0; k < n; ++k) {   // 還沒擲的骰子：從洞口露出一角
        float px = (n == 1 ? 0 : (-0.5f + (float)k / (n - 1)) * w * 0.55f) - 4, py = -h * 0.84f + (k % 2) * 7.f;
        al_draw_filled_rounded_rectangle(px, py, px + 9, py + 8, 1.5f, 1.5f, scale(color(inside[k]), 0.85f));
        al_draw_filled_rectangle(px + 0.5f, py, px + 8.5f, py + 2.5f, mix(color(inside[k]), CREAM, 0.35f));
    }
}

// ----- 單段下注木牌：金牌（第一名）拿牌上的錢、銀牌（第二名）+1、其他 -1 -----
void legTile(const Rect& r, int c, int value) {
    imageTinted(art("tile"), {r.x - 1, r.y - 1, r.w * 1.06f + 1, r.h * 1.05f + 1}, mix(color(c), WHITE, 0.22f));
    const ALLEGRO_COLOR brown = rgb(92, 60, 24), red = rgb(176, 72, 56);

    if (r.h < 64) {   // 拿在手上的小牌：只畫金牌和數字
        float R = std::min(r.w, r.h) * 0.34f, y = r.cy() - R * 0.15f;
        medal(r.cx(), y, R, true);
        centeredText(r.h > 40 ? FontRole::SerifSmall : FontRole::SerifTiny, brown, r.cx(), y, std::to_string(value));
        return;
    }
    float R = r.w * 0.25f, my = r.y + r.h * 0.43f;
    medal(r.cx(), my, R, true);
    centeredText(R > 17 ? FontRole::Serif : FontRole::SerifSmall, brown, r.cx(), my, std::to_string(value));
    // 下排：銀牌 +1、叉叉 -1
    Rect b = {r.x + 5, r.y + r.h * 0.7f, r.w - 10, r.h * 0.25f};
    al_draw_filled_rounded_rectangle(b.x, b.y, b.x + b.w, b.y + b.h, 3, 3, rgba(255, 250, 236, 0.92f));
    float rr = b.h * 0.26f, xx = b.x + b.w * 0.62f, k = rr * 0.8f;
    medal(b.x + b.w * 0.16f, b.cy() - rr * 0.3f, rr, false);
    centeredText(FontRole::SerifTiny, rgb(52, 48, 44), b.x + b.w * 0.36f, b.cy(), "+1");
    al_draw_line(xx - k, b.cy() - k, xx + k, b.cy() + k, red, 2);
    al_draw_line(xx - k, b.cy() + k, xx + k, b.cy() - k, red, 2);
    centeredText(FontRole::SerifTiny, red, b.x + b.w * 0.84f, b.cy(), "-1");
}

// 終局下注卡（正面）：外框 = 玩家的顏色，裡面 = 押的那隻烏龜
void raceCard(const Rect& r, int c, int player) {
    ALLEGRO_COLOR pc = playerColor(player);
    al_draw_filled_rounded_rectangle(r.x, r.y + 2, r.x + r.w, r.y + r.h + 2, 5, 5, scale(pc, 0.6f));   // 厚度
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 5, 5, pc);
    al_draw_filled_rounded_rectangle(r.x + 4, r.y + 4, r.x + r.w - 4, r.y + r.h - 4, 3, 3, mix(color(c), rgb(250, 246, 234), 0.8f));
    float s = r.w / 64.f;
    al_draw_filled_ellipse(r.cx(), r.cy() + 16 * s, 24 * s, 5 * s, rgba(80, 120, 120, 0.18f));   // 腳下一圈水波
    turtle(r.cx() - 2 * s, r.cy() + 14 * s, s * 0.95f, c, false);
    al_draw_text(FontCenter::get()[FontRole::Tiny], pc, r.x + 8, r.y + 5, 0, playerSeal(player));
}

// 卡背：插畫 + 玩家顏色的外框，左上角是他的印章
void cardBack(const Rect& r, int player) {
    ALLEGRO_COLOR pc = playerColor(player);
    al_draw_filled_rounded_rectangle(r.x, r.y + 2, r.x + r.w, r.y + r.h + 2, 5, 5, scale(pc, 0.55f));   // 厚度
    image(art("card_back"), r);
    al_draw_rounded_rectangle(r.x + 1.5f, r.y + 1.5f, r.x + r.w - 1.5f, r.y + r.h - 1.5f, 4, 4, pc, 3);
    if (r.w < 40) return;   // 太小的卡靠顏色就認得出來
    float ss = std::min(18.f, r.w * 0.32f);
    al_draw_filled_rounded_rectangle(r.x + 5, r.y + 5, r.x + 5 + ss, r.y + 5 + ss, 2, 2, rgb(250, 244, 230));
    centeredText(FontRole::Tiny, pc, r.x + 5 + ss / 2, r.y + 5 + ss / 2, playerSeal(player));
}

void coin(float x, float y, float r) {
    ALLEGRO_BITMAP* b = art("coin");
    float w = r * 2.3f, h = w * aspect(b);
    image(b, {x - w / 2, y - h * 0.48f, w, h});
}
// 九宮格貼圖：四個角照比例 k 縮放、四邊和中間拉長 → 木框不會因為拉伸而變粗
//   l、t、rt、bt = 角在原圖裡的大小（左、上、右、下）
static void nineSlice(ALLEGRO_BITMAP* b, float x, float y, float w, float h, float l, float t, float rt, float bt, float k) {
    const float bw = al_get_bitmap_width(b), bh = al_get_bitmap_height(b);
    const float sx[4] = {0, l, bw - rt, bw}, sy[4] = {0, t, bh - bt, bh};
    const float dx[4] = {x, x + l * k, x + w - rt * k, x + w}, dy[4] = {y, y + t * k, y + h - bt * k, y + h};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            al_draw_scaled_bitmap(b, sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j], dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j], 0);
}

// 冠軍／墊底的放牌墊：上面一排是標誌、名稱、獎金階梯 8 5 3 2 1；下面一排放卡（由左往右，越左越早放）
Rect raceSlot(const Rect& r) { return {r.x + 17, r.y + 73, 52, 72}; }

void raceMat(const Rect& r, bool winner) {
    ALLEGRO_COLOR ink = winner ? rgb(120, 82, 24) : rgb(248, 240, 222);
    const float k = 0.24f, ox = 39 * k, oy = 32 * k;   // 角落的荷花（枯葉）會凸出框外一點
    al_draw_filled_rounded_rectangle(r.x + 1, r.y + 6, r.x + r.w - 1, r.y + r.h + 5, 6, 6, winner ? rgb(118, 98, 55) : rgb(62, 53, 42));   // 厚度
    nineSlice(art(winner ? "mat_win" : "mat_lose"), r.x - ox, r.y - oy, r.w + ox, r.h + oy, 180, 150, 55, 55, k);
    al_draw_text(FontCenter::get()[FontRole::Heading], ink, r.x + 44, r.y + 17, 0, winner ? "冠軍" : "墊底");
    // 獎金：猜對的人依先後拿，猜錯 -1
    for (int i = 0; i < 5; ++i) {
        float cx = r.x + 126 + i * 22.f, cy = r.y + 31, cr = 10 - i * 0.7f;
        al_draw_filled_circle(cx, cy + 1.5f, cr + 1.2f, rgb(120, 78, 24));
        al_draw_filled_circle(cx, cy, cr, rgb(248, 206, 84));
        centeredText(FontRole::SerifTiny, rgb(92, 60, 24), cx, cy, std::to_string(config::turtlePay[i]));
    }
    ALLEGRO_COLOR bad = winner ? rgb(176, 72, 56) : rgb(236, 150, 130);
    float xx = r.x + r.w - 46, yy = r.y + 54;
    al_draw_line(xx - 4, yy - 4, xx + 4, yy + 4, bad, 2);
    al_draw_line(xx - 4, yy + 4, xx + 4, yy - 4, bad, 2);
    centeredText(FontRole::SerifTiny, bad, xx + 20, yy, "-1");
    al_draw_line(r.x + 16, r.y + 66, r.x + r.w - 16, r.y + 66, withAlpha(ink, 0.2f), 1);
    // 第一張卡的位置（虛線框）
    Rect slot = raceSlot(r);
    for (int i = 0; i < 10; ++i) {
        float t0 = i / 10.f, t1 = (i + 0.55f) / 10.f;
        al_draw_line(slot.x, slot.y + slot.h * t0, slot.x, slot.y + slot.h * t1, withAlpha(ink, 0.35f), 1);
        al_draw_line(slot.x + slot.w, slot.y + slot.h * t0, slot.x + slot.w, slot.y + slot.h * t1, withAlpha(ink, 0.35f), 1);
    }
}

// 電腦玩家的座位墊：外框是他的顏色（左邊比較寬），裡面是淡淡的同色系草蓆
void playerMat(const Rect& r, int player, bool active) {
    ALLEGRO_COLOR pc = playerColor(player);
    ALLEGRO_COLOR in = mix(pc, rgb(246, 238, 220), active ? 0.8f : 0.86f);
    al_draw_filled_rounded_rectangle(r.x, r.y + 6, r.x + r.w, r.y + r.h + 6, 10, 10, scale(pc, 0.55f));   // 厚度
    al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 10, 10, pc);
    al_draw_filled_rounded_rectangle(r.x + 12, r.y + 5, r.x + r.w - 5, r.y + r.h - 5, 7, 7, in);
    for (float y = r.y + 13; y < r.y + r.h - 8; y += 7) al_draw_line(r.x + 16, y, r.x + r.w - 9, y, rgba(90, 70, 40, 0.05f), 1);   // 草蓆的紋路
    al_draw_line(r.x + 10, r.y + 1.5f, r.x + r.w - 10, r.y + 1.5f, rgba(255, 255, 255, 0.3f), 1.5f);
}

// ----- 池塘 -----
void stone(float cx, float cy, float w, float h, unsigned seed) {
    ALLEGRO_BITMAP* b = art("stone");
    float iw = w * 1.08f, ih = std::min(iw * aspect(b), h * 1.2f);
    blob(cx + w * 0.1f, cy + h * 0.3f, w * 0.55f, h * 0.48f, seed, 0.07f, rgba(8, 40, 44, 0.42f), rgba(8, 40, 44, 0));        // 水裡的影子
    blob(cx, cy + h * 0.18f, w * 0.6f, h * 0.44f, seed, 0.07f, rgba(235, 250, 244, 0), rgba(235, 250, 244, 0.14f));           // 水線
    image(b, {cx - iw / 2, cy - ih / 2 + 6, iw, ih}, 1, seed % 2);   // 有的左右翻轉，看起來才不會都一樣
}

void tray(float cx, float cy, float w) {
    ALLEGRO_BITMAP* b = art("tray");
    float h = w * aspect(b);
    al_draw_filled_ellipse(cx + w * 0.04f, cy + h * 0.22f, w * 0.5f, h * 0.36f, rgba(8, 40, 44, 0.3f));
    image(b, {cx - w / 2, cy - h / 2, w, h});
}

void background() { image(art("pond"), {0, 0, 1280, 720}); }
// 觀眾板
//    +1 荷葉：烏龜踩上去會被彈到前面一格（葉子上的箭頭朝前）
//    -1 爛泥：烏龜踩上去會滑回後面一格（箭頭朝後，暗紅）
// 兩個箭頭（»）：朝 dir 方向（弧度，0 = 往右）；y 方向壓扁一點，像畫在平放的葉子上
static void chevrons(float x, float y, float r, float dir, ALLEGRO_COLOR c) {
    float ux = std::cos(dir), uy = std::sin(dir) * 0.8f, nx = -std::sin(dir), ny = std::cos(dir) * 0.8f;
    for (int i = 0; i < 2; ++i) {
        float k = -0.1f + i * 0.36f;                          // 沿著前進方向排兩個
        float cx = x + ux * r * k, cy = y + uy * r * k;
        float tx = cx + ux * r * 0.12f, ty = cy + uy * r * 0.12f;   // 尖端
        float bx = cx - ux * r * 0.14f, by = cy - uy * r * 0.14f;   // 兩翼的根
        al_draw_line(bx + nx * r * 0.26f, by + ny * r * 0.26f, tx, ty, c, r * 0.12f);
        al_draw_line(tx, ty, bx - nx * r * 0.26f, by - ny * r * 0.26f, c, r * 0.12f);
    }
}

void spectator(float x, float y, float r, int face, int owner, float alpha, float dir) {
    const bool lily = face > 0;
    ALLEGRO_BITMAP* b = art(lily ? "lilypad" : "mud");
    float w = r * (lily ? 2.53f : 2.4f), h = w * aspect(b);
    al_draw_filled_ellipse(x + w * 0.05f, y + h * 0.13f, w * 0.48f, h * 0.45f, rgba(8, 40, 44, 0.25f * alpha));   // 影子
    image(b, {x - w / 2, y - h / 2, w, h}, alpha, lily && std::cos(dir) > 0);   // 荷葉的缺口朝後
    if (lily) chevrons(x, y, r, dir, withAlpha(CREAM, alpha));                        // 箭頭朝前
    else chevrons(x, y, r, dir + PI, rgba(250, 200, 170, alpha));                     // 箭頭朝後
    if (owner >= 0) {   // 主人的印章（他的顏色）
        float sx = x + r * 0.78f, sy = y - r * 0.7f, ss = std::max(14.f, r * 0.62f);
        al_draw_filled_rounded_rectangle(sx - ss / 2, sy - ss / 2, sx + ss / 2, sy + ss / 2, 2, 2, withAlpha(playerColor(owner), alpha));
        al_draw_rounded_rectangle(sx - ss / 2, sy - ss / 2, sx + ss / 2, sy + ss / 2, 2, 2, withAlpha(rgba(255, 250, 236, 0.8f), alpha), 1);
        centeredText(FontRole::Tiny, withAlpha(rgb(255, 246, 236), alpha), sx, sy, playerSeal(owner));
    }
}

void seal(float x, float y, float size, int player, bool active) {
    ALLEGRO_COLOR pc = playerColor(player);
    float h = size / 2;
    if (active) al_draw_filled_rounded_rectangle(x - h, y - h, x + h, y + h, 4, 4, pc);
    else {
        al_draw_filled_rounded_rectangle(x - h, y - h, x + h, y + h, 4, 4, rgba(255, 250, 236, 0.5f));
        al_draw_rounded_rectangle(x - h + 1, y - h + 1, x + h - 1, y + h - 1, 4, 4, pc, 2);
    }
    ALLEGRO_FONT* f = FontCenter::get()[size > 30 ? FontRole::Heading : FontRole::Body];
    al_draw_text(f, active ? rgb(255, 246, 236) : pc, x, y - al_get_font_line_height(f) / 2.f - 1, ALLEGRO_ALIGN_CENTRE, playerSeal(player));
}

void mark(float x, float y, float size, ALLEGRO_COLOR c) {
    // 標誌：圓頂（殼）＋ 一個圓（頭）＋ 一條地平線 → 一眼就是烏龜
    float r = size * 0.36f, cx = x + size * 0.42f, by = y + size * 0.62f;
    al_draw_filled_pieslice(cx, by, r, PI, PI, c);
    al_draw_filled_circle(cx + r + size * 0.14f, by - size * 0.12f, size * 0.1f, c);
    al_draw_filled_rectangle(x, by + size * 0.08f, x + size, by + size * 0.08f + std::max(1.5f, size * 0.05f), c);
}

}  // namespace turtleart
