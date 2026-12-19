#include "PuzzleArt.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "PieceArt.h"
#include "../common/TableArt.h"

using namespace gfx;

namespace puzzleart {

float cellSize(const Rect& r) { return r.w * 0.17f; }

void origin(const PuzzleCard& c, const Rect& r, float& px, float& py) {
    float cell = cellSize(r), head = r.h * 0.23f, foot = r.h * 0.04f;   // 上方留給分數與獎勵
    px = r.x + (r.w - c.w * cell) / 2;
    py = r.y + head + (r.h - head - foot - c.h * cell) / 2;
}

// 板子插畫 379×488：上面 456 是板面，下面 32 是側面的兩層厚度。九宮格拉伸：圓角不變形，中間拉長
void board(Board type, const Rect& r, float k, float th, float alpha) {
    static const char* name[3] = {"board_light", "board_gray", "board_back"};
    ALLEGRO_BITMAP* b = pieceart::art(name[(int)type]);
    const float W = (float)al_get_bitmap_width(b), H = (float)al_get_bitmap_height(b), FACE = 456, CAP = 36, c = CAP * k;
    const float sx[4] = {0, CAP, W - CAP, W}, sy[5] = {0, CAP, FACE - CAP, FACE, H};
    const float dx[4] = {r.x, r.x + c, r.x + r.w - c, r.x + r.w};
    const float dy[5] = {r.y, r.y + c, r.y + r.h - c, r.y + r.h, r.y + r.h + th};
    const ALLEGRO_COLOR tint = al_map_rgba_f(alpha, alpha, alpha, alpha);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 3; ++i)
            al_draw_tinted_scaled_bitmap(b, tint, sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j], dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j], 0);
}

void pile(Board type, const Rect& r, int n) {
    for (int i = n - 1; i >= 1; --i) board(type, {r.x, r.y + i * 3.f, r.w, r.h}, r.w / 379, r.w * 0.05f);
}

void card(const PuzzleCard& c, const Rect& r, const PuzzleCard* base, float alpha) {
    auto& fc = FontCenter::get();
    double t = DataCenter::get().clock;
    bool dk = c.advanced;
    float cell = cellSize(r);
    float in = r.w * 0.05f;
    board(dk ? Board::Gray : Board::Light, r, r.w / 379, std::max(2.f, r.w * 0.05f), alpha);

    // 分數：左上角一個襯線數字（0 分就不寫）
    ALLEGRO_COLOR ink = dk ? tableart::washi() : tableart::ink();
    ALLEGRO_FONT* nf = r.w >= 150 ? fc[FontRole::Serif] : (r.w >= 90 ? fc[FontRole::SerifSmall] : fc[FontRole::SerifTiny]);
    float nx = r.x + in + r.w * 0.05f, ny = r.y + in + r.h * 0.015f;
    if (c.points > 0) al_draw_text(nf, withAlpha(ink, alpha), nx, ny, 0, std::to_string(c.points).c_str());

    // 獎勵：右上角一個立體的小拼塊（橫著放，一眼看出是哪一塊）
    Shape rs = baseShape(c.reward);
    if (rs.height() > rs.width()) rs = rs.rotated();
    float rc = std::max(4.f, r.w * 0.11f);
    float rx = r.x + r.w - in - r.w * 0.04f - rs.width() * rc;
    float ry = r.y + in + r.h * 0.035f + rc * 0.25f;
    pieceart::block(rs.cells, pieceart::typeColor(c.reward), rx, ry, rc, alpha, rc * 0.25f);

    // 洞與已放上的拼塊
    float px, py;
    origin(c, r, px, py);
    std::vector<Cell> holes;
    for (int y = 0; y < PuzzleCard::N; ++y)
        for (int x = 0; x < PuzzleCard::N; ++x)
            if (c.mask[y][x]) holes.push_back({x, y});
    if (alpha > 0.5f) pieceart::recess(holes, px, py, cell, dk);
    struct Placed { std::vector<Cell> cells; ALLEGRO_COLOR color; float a; };
    std::vector<Placed> placed;
    for (int id = 0; id < (int)c.placedTypes.size(); ++id) {
        std::vector<Cell> cells;   // 同一片拼塊的格子 → 畫成一整片
        for (int y = 0; y < PuzzleCard::N; ++y)
            for (int x = 0; x < PuzzleCard::N; ++x)
                if (c.owner[y][x] == id) cells.push_back({x, y});
        if (cells.empty()) continue;
        bool ghost = base && id >= (int)base->placedTypes.size();
        float a = alpha * (ghost ? 0.55f + 0.2f * (float)std::sin(t * 5) : 1.f);
        for (auto& cl : cells)
            al_draw_filled_rectangle(px + cl.x * cell + 1, py + cl.y * cell + 2, px + (cl.x + 1) * cell + 1,
                                     py + (cl.y + 1) * cell + 2, rgba(0, 0, 0, 0.25f * a));
        placed.push_back({cells, pieceart::typeColor(c.placedTypes[id]), a});
    }
    // 全部的拼塊一起，由上往下一排一排畫
    for (int y = 0; y < PuzzleCard::N; ++y)
        for (auto& p : placed) pieceart::blockRow(p.cells, p.color, px, py, cell, p.a, cell * 0.2f, y);
}

void back(const Rect& r) { board(Board::Back, r, r.w / 379, std::max(2.f, r.w * 0.05f)); }

}  // namespace puzzleart
