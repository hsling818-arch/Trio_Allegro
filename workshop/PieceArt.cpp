#include "PieceArt.h"
#include <algorithm>
#include <cmath>
#include "../core/Draw.h"
#include "../core/ImageCenter.h"

using namespace gfx;

namespace pieceart {

ALLEGRO_BITMAP* art(const std::string& name) { return ImageCenter::get().get("assets/workshop/" + name + ".png"); }

ALLEGRO_COLOR typeColor(int type) {
    // 像上了色的實木積木：飽和但不刺眼，9 種彼此分得開，在淺色木桌上也夠清楚
    static const int c[PIECE_COUNT][3] = {
        {236, 184, 48},    // 單格：芥末黃
        {104, 170, 84},    // 雙格：葉綠
        {58, 112, 196},    // 直三：鈷藍
        {28, 150, 150},    // 彎三：青綠
        {206, 64, 58},     // 直四：朱紅
        {128, 86, 170},    // 方四：紫
        {234, 128, 48},    // T 四：橘
        {222, 104, 140},   // L 四：粉紅
        {78, 76, 84},      // S 四：炭灰
    };
    int t = (type >= 0 && type < PIECE_COUNT) ? type : 0;
    return rgb(c[t][0], c[t][1], c[t][2]);
}

static bool has(const std::vector<Cell>& cs, int x, int y) {
    for (auto& c : cs)
        if (c.x == x && c.y == y) return true;
    return false;
}

// 積木的圖是一顆方塊：上面 128×128 是頂面，下面 35 是正面的厚度。
// 把一顆方塊的圖接成任意形狀：每一格切成四個角，看旁邊有沒有相鄰的格子，決定要貼「外角、邊、還是中間」
static void blockLayer(ALLEGRO_BITMAP* b, const std::vector<Cell>& cells, float x, float y, float s, float depth, ALLEGRO_COLOR tint, int onlyRow) {
    const float Q = 64, M = 8, WALL = 35;   // 圖上：四分之一格的大小、中間平坦處取樣的寬度、正面的高度
    for (auto& c : cells) {
        if (onlyRow >= 0 && c.y != onlyRow) continue;
        const float gx = x + c.x * s, ty = y - depth + c.y * s, h = s / 2;
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                bool sideX = has(cells, c.x + (i ? 1 : -1), c.y);   // 左（右）邊有相鄰格 → 這一側不畫邊
                bool sideY = has(cells, c.x, c.y + (j ? 1 : -1));
                float sx = sideX ? (i ? Q : Q - M) : i * Q, sw = sideX ? M : Q;
                float sy = sideY ? (j ? Q : Q - M) : j * Q, sh = sideY ? M : Q;
                al_draw_tinted_scaled_bitmap(b, tint, sx, sy, sw, sh, gx + i * h, ty + j * h, h, h, 0);
            }
        if (has(cells, c.x, c.y + 1)) continue;   // 下面還有格子 → 看不到正面
        for (int i = 0; i < 2; ++i) {
            bool side = has(cells, c.x + (i ? 1 : -1), c.y);
            float sx = side ? (i ? Q : Q - M) : i * Q, sw = side ? M : Q;
            al_draw_tinted_scaled_bitmap(b, tint, sx, 2 * Q, sw, WALL, gx + i * h, ty + s, h, depth, 0);
        }
    }
}

// 畫一片拼塊；onlyRow >= 0 時只畫那一橫排
static void drawBlock(const std::vector<Cell>& cells, ALLEGRO_COLOR base, float x, float y, float s, float alpha, float depth, int onlyRow) {
    blockLayer(art("block"), cells, x, y, s, depth, withAlpha(base, alpha), onlyRow);
    // 內凹的折角：補一小點深色，兩條邊才接得起來；格子之間一條淺刻線
    const float ty = y - depth, e = std::max(1.f, s * 0.035f);
    for (auto& c : cells) {
        if (onlyRow >= 0 && c.y != onlyRow) continue;
        float x0 = x + c.x * s, y0 = ty + c.y * s;
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                int dx = i ? 1 : -1, dy = j ? 1 : -1;
                if (!has(cells, c.x + dx, c.y) || !has(cells, c.x, c.y + dy) || has(cells, c.x + dx, c.y + dy)) continue;
                float cx = x0 + i * s, cy = y0 + j * s;
                al_draw_filled_rectangle(cx - (i ? e : 0), cy - (j ? e : 0), cx + (i ? 0 : e), cy + (j ? 0 : e), withAlpha(scale(base, 0.35f), alpha));
            }
        if (has(cells, c.x + 1, c.y)) {
            al_draw_line(x0 + s, y0 + s * 0.2f, x0 + s, y0 + s * 0.8f, rgba(0, 0, 0, 0.2f * alpha), 1);
            al_draw_line(x0 + s + 1, y0 + s * 0.2f, x0 + s + 1, y0 + s * 0.8f, rgba(255, 255, 255, 0.25f * alpha), 1);
        }
        if (has(cells, c.x, c.y - 1)) {
            al_draw_line(x0 + s * 0.2f, y0, x0 + s * 0.8f, y0, rgba(0, 0, 0, 0.2f * alpha), 1);
            al_draw_line(x0 + s * 0.2f, y0 + 1, x0 + s * 0.8f, y0 + 1, rgba(255, 255, 255, 0.25f * alpha), 1);
        }
    }
    blockLayer(art("block_gloss"), cells, x, y, s, depth, rgba(255, 255, 255, 0.85f * alpha), onlyRow);   // 亮光
}

void blockRow(const std::vector<Cell>& cells, ALLEGRO_COLOR color, float x, float y, float s, float alpha, float depth, int row) {
    drawBlock(cells, color, x, y, s, alpha, depth, row);
}

void block(const std::vector<Cell>& cells, ALLEGRO_COLOR color, float x, float y, float s, float alpha, float depth) {
    drawBlock(cells, color, x, y, s, alpha, depth < 0 ? s * 0.26f : depth, -1);
}

void shape(const Shape& sh, int type, float x, float y, float s, float alpha, float depth) {
    block(sh.cells, typeColor(type), x, y, s, alpha, depth);
}

void mask(const std::vector<Cell>& cells, float x, float y, float s) {
    for (auto& c : cells) al_draw_filled_rectangle(x + c.x * s, y + c.y * s, x + (c.x + 1) * s, y + (c.y + 1) * s, rgb(0, 0, 0));
}

// 雙層板的凹槽：和積木一樣切成四個角來拼
void recess(const std::vector<Cell>& cells, float x, float y, float s, bool gray) {
    blockLayer(art(gray ? "hole_gray" : "hole_light"), cells, x, y, s, 0, rgb(255, 255, 255), -1);
    for (auto& c : cells) {   // 格子之間的刻線
        const float x2 = x + (c.x + 1) * s, y2 = y + (c.y + 1) * s, m = s * 0.04f;
        const float top = has(cells, c.x, c.y - 1) ? 0 : s * 0.2f, left = has(cells, c.x - 1, c.y) ? 0 : s * 0.08f;
        if (has(cells, c.x + 1, c.y)) {
            al_draw_line(x2, y2 - s + top, x2, y2 - m, rgba(0, 0, 0, 0.5f), 1);
            al_draw_line(x2 + 1, y2 - s + top, x2 + 1, y2 - m, rgba(255, 255, 255, 0.25f), 1);
        }
        if (has(cells, c.x, c.y + 1)) {
            al_draw_line(x2 - s + left, y2, x2 - m, y2, rgba(0, 0, 0, 0.5f), 1);
            al_draw_line(x2 - s + left, y2 + 1, x2 - m, y2 + 1, rgba(255, 255, 255, 0.25f), 1);
        }
    }
}

void lock(float x, float y, float s) {
    ALLEGRO_BITMAP* b = art("lock");
    const float h = s * 1.5f, w = h / aspect(b);   // 比格子大一點才看得清楚
    image(b, {x + (s - w) / 2, y + (s - h) / 2, w, h});
}

void medal(float cx, float cy, float r, float alpha) {
    ALLEGRO_BITMAP* b = art("medal");
    const float h = 2 * r * aspect(b);
    image(b, {cx - r, cy - h * 0.47f, 2 * r, h}, alpha);
}

}  // namespace pieceart
