#include "PuzzleCard.h"
#include <algorithm>

PuzzleCard::PuzzleCard() {
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) fill[y][x] = owner[y][x] = -1;
}

int PuzzleCard::area() const {
    int n = 0;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) n += mask[y][x];
    return n;
}

int PuzzleCard::emptyCells() const {
    int n = 0;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) n += (mask[y][x] && fill[y][x] < 0);
    return n;
}

bool PuzzleCard::canPlace(const Shape& s, int ox, int oy) const {
    if (!valid()) return false;
    for (const auto& c : s.cells) {
        int x = ox + c.x, y = oy + c.y;
        if (x < 0 || y < 0 || x >= N || y >= N) return false;
        if (!mask[y][x] || fill[y][x] >= 0) return false;   // 不是洞，或已經被填
    }
    return true;
}

void PuzzleCard::place(const Shape& s, int type, int ox, int oy) {
    int id = (int)placedTypes.size();
    for (const auto& c : s.cells) {
        fill[oy + c.y][ox + c.x] = type;
        owner[oy + c.y][ox + c.x] = id;
    }
    placedTypes.push_back(type);
}

PuzzleCard PuzzleCard::generate(int id, bool advanced, std::mt19937& rng) {
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };

    PuzzleCard p;
    p.id = id;
    p.advanced = advanced;
    int target = advanced ? rnd(8, 11) : rnd(3, 6);

    // 一塊一塊往上拼，每一塊都要貼著已經拼好的部分
    bool g[N][N] = {};
    int filled = 0;
    for (int tries = 0; tries < 400 && filled < target; ++tries) {
        int left = target - filled;
        int t;
        if (left >= 4 && rnd(0, 2) > 0) t = rnd(P4I, P4S);
        else if (left >= 3 && rnd(0, 1)) t = rnd(P3I, P3L);
        else if (left >= 2) t = P2;
        else t = P1;
        auto ori = allOrientations(t);
        Shape s = ori[rnd(0, (int)ori.size() - 1)];
        int ox = rnd(0, N - s.width()), oy = rnd(0, N - s.height());
        bool ok = true, touch = (filled == 0);
        for (auto& c : s.cells) {
            int x = ox + c.x, y = oy + c.y;
            if (g[y][x]) { ok = false; break; }
            const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; ++k) {
                int nx = x + dx[k], ny = y + dy[k];
                if (nx >= 0 && ny >= 0 && nx < N && ny < N && g[ny][nx]) touch = true;
            }
        }
        if (!ok || !touch) continue;
        for (auto& c : s.cells) g[oy + c.y][ox + c.x] = true;
        filled += s.size();
    }

    // 移到左上角，記錄實際大小
    int minx = N, miny = N, maxx = 0, maxy = 0;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
            if (g[y][x]) { minx = std::min(minx, x); miny = std::min(miny, y); maxx = std::max(maxx, x); maxy = std::max(maxy, y); }
    for (int y = miny; y <= maxy; ++y)
        for (int x = minx; x <= maxx; ++x) p.mask[y - miny][x - minx] = g[y][x];
    p.w = maxx - minx + 1;
    p.h = maxy - miny + 1;

    // 獎勵與分數：拼圖越大越值錢，給的獎勵拼塊越好，分數就越少
    int a = p.area();
    if (!advanced) {
        // 白色拼圖（參考原版的設計方向）：主要是「拼來換更好的積木」，分數 0~1 為主
        // 價值 = 格數 - 1，分給「獎勵積木的級數」和「分數」：沒分的拼圖一定給比較好的積木
        int value = a - 1;
        int r = rnd(0, 9);
        int pts = r < 5 ? 0 : (r < 9 ? 1 : 2);
        int lvl = std::max(1, std::min(4, value - pts));
        pts = std::max(0, std::min(2, value - lvl));
        p.reward = (lvl == 1) ? P1 : (lvl == 2) ? P2 : (lvl == 3) ? rnd(P3I, P3L) : rnd(P4I, P4S);
        p.points = pts;
    } else {
        int lvl = rnd(0, 9) < 4 ? 2 : (rnd(0, 2) ? 3 : 4);
        p.reward = (lvl == 2) ? P2 : (lvl == 3) ? rnd(P3I, P3L) : rnd(P4I, P4S);
        p.points = std::max(2, std::min(5, a - 6 - (lvl - 2)));
    }
    return p;
}
