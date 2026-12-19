#ifndef PIECEART_H
#define PIECEART_H

#include <allegro5/allegro.h>
#include <string>
#include <vector>
#include "Polyomino.h"

// 拼塊的畫法：圖片都在 assets/workshop/
namespace pieceart {
ALLEGRO_BITMAP* art(const std::string& name);   // assets/workshop/<name>.png
ALLEGRO_COLOR typeColor(int type);

// 立體拼塊：s = 一格的大小，depth = 厚度（-1 = 自動）
void block(const std::vector<Cell>& cells, ALLEGRO_COLOR color, float x, float y, float s, float alpha = 1, float depth = -1);
void shape(const Shape& sh, int type, float x, float y, float s, float alpha = 1, float depth = -1);
// 只畫某一橫排：拼圖上的拼塊要由上往下一排一排畫，前面的才會擋住後面的
void blockRow(const std::vector<Cell>& cells, ALLEGRO_COLOR color, float x, float y, float s, float alpha, float depth, int row);

void mask(const std::vector<Cell>& cells, float x, float y, float s);                // 黑色輪廓，畫陰影用
void recess(const std::vector<Cell>& cells, float x, float y, float s, bool gray);   // 拼圖上的凹槽
void lock(float x, float y, float s);                                                // 鎖頭
void medal(float cx, float cy, float r, float alpha = 1);                            // 大師行動的金幣
}  // namespace pieceart

#endif