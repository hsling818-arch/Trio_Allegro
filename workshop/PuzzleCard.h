#ifndef PUZZLECARD_H
#define PUZZLECARD_H

#include <random>
#include <vector>
#include "Polyomino.h"

// ----- 拼圖卡：最大 5x5，mask 為 true 的格子是要填滿的洞 -----
class PuzzleCard {
public:
    static const int N = 5;

    int id = -1;          // -1 = 空位
    bool advanced = false;// false = 白色（基礎），true = 灰色（進階）
    int points = 0;       // 完成時得分
    int reward = P1;      // 完成時從公共庫存拿的拼塊種類
    int w = 0, h = 0;
    bool mask[N][N] = {};
    int fill[N][N];       // -1 = 空，其它 = 放在這格的拼塊種類
    int owner[N][N];      // 這格屬於第幾個放上去的拼塊（畫出每片拼塊的邊界用）
    std::vector<int> placedTypes;   // 已放上的拼塊（完成後要還給玩家）

    PuzzleCard();
    bool valid() const { return id >= 0; }
    int area() const;
    int emptyCells() const;
    bool canPlace(const Shape& s, int ox, int oy) const;
    void place(const Shape& s, int type, int ox, int oy);
    bool complete() const { return valid() && emptyCells() == 0; }

    // 隨機產生一張拼圖：用隨機拼塊拼出形狀，所以一定解得開
    static PuzzleCard generate(int id, bool advanced, std::mt19937& rng);
};

#endif
