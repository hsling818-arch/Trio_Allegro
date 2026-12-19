#ifndef POLYOMINO_H
#define POLYOMINO_H

#include <algorithm>
#include <vector>

// 拼塊形狀（多格骨牌）
// Shape 是一組格子座標，可以旋轉 / 翻面；normalize 讓左上角對齊 (0,0)
struct Cell {
    int x, y;
    bool operator<(const Cell& o) const { return y != o.y ? y < o.y : x < o.x; }
    bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
};

class Shape {
public:
    std::vector<Cell> cells;

    Shape() = default;
    explicit Shape(std::vector<Cell> c) : cells(std::move(c)) { normalize(); }

    void normalize() {
        if (cells.empty()) return;
        int mx = cells[0].x, my = cells[0].y;
        for (auto& c : cells) { mx = std::min(mx, c.x); my = std::min(my, c.y); }
        for (auto& c : cells) { c.x -= mx; c.y -= my; }
        std::sort(cells.begin(), cells.end());
    }
    // 順時針轉 90 度（螢幕座標 y 向下）
    Shape rotated() const {
        std::vector<Cell> v;
        for (auto& c : cells) v.push_back({-c.y, c.x});
        return Shape(v);
    }
    // 左右翻面
    Shape flipped() const {
        std::vector<Cell> v;
        for (auto& c : cells) v.push_back({-c.x, c.y});
        return Shape(v);
    }
    int width() const { int w = 0; for (auto& c : cells) w = std::max(w, c.x + 1); return w; }
    int height() const { int h = 0; for (auto& c : cells) h = std::max(h, c.y + 1); return h; }
    int size() const { return (int)cells.size(); }
    bool operator==(const Shape& o) const { return cells == o.cells; }
};

// 9 種拼塊：1 級 1 種、2 級 1 種、3 級 2 種、4 級 5 種
enum PieceType { P1 = 0, P2, P3I, P3L, P4I, P4O, P4T, P4L, P4S, PIECE_COUNT };

struct PieceInfo {
    const char* name;
    int level;
    std::vector<Cell> cells;
    int reserveCount;   // 公共庫存數量
};

inline const PieceInfo& pieceInfo(int t) {
    static const PieceInfo info[PIECE_COUNT] = {
        {"單格", 1, {{0, 0}}, 20},
        {"雙格", 2, {{0, 0}, {1, 0}}, 15},
        {"直三", 3, {{0, 0}, {1, 0}, {2, 0}}, 10},
        {"彎三", 3, {{0, 0}, {0, 1}, {1, 1}}, 10},
        {"直四", 4, {{0, 0}, {1, 0}, {2, 0}, {3, 0}}, 6},
        {"方四", 4, {{0, 0}, {1, 0}, {0, 1}, {1, 1}}, 6},
        {"T 四", 4, {{0, 0}, {1, 0}, {2, 0}, {1, 1}}, 6},
        {"L 四", 4, {{0, 0}, {0, 1}, {0, 2}, {1, 2}}, 6},
        {"S 四", 4, {{1, 0}, {2, 0}, {0, 1}, {1, 1}}, 6},
    };
    return info[t];
}

inline int pieceLevel(int t) { return pieceInfo(t).level; }
inline Shape baseShape(int t) { return Shape(pieceInfo(t).cells); }

// 某種拼塊所有不重複的擺法（旋轉 4 次 × 是否翻面）
inline std::vector<Shape> allOrientations(int t) {
    std::vector<Shape> out;
    Shape s = baseShape(t);
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < 4; ++r) {
            if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
            s = s.rotated();
        }
        s = s.flipped();
    }
    return out;
}

#endif
