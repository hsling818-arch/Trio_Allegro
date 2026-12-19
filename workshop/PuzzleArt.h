#ifndef PUZZLEART_H
#define PUZZLEART_H

#include "../core/Draw.h"
#include "PuzzleCard.h"

// 拼圖卡的畫法（遊戲畫面和規則書的圖例共用）
// 白色拼圖：象牙白雙層板；灰色（進階）拼圖：石板灰雙層板。上層挖洞、露出下層
namespace puzzleart {
float cellSize(const Rect& r);                                       // 卡片大小 → 每格多大
void origin(const PuzzleCard& c, const Rect& r, float& px, float& py); // 洞的左上角
// base 不為 nullptr 時：比 base 多出來的拼塊畫成半透明（大師行動暫放）
void card(const PuzzleCard& c, const Rect& r, const PuzzleCard* base = nullptr, float alpha = 1.f);
// 一張空白的雙層板：k = 圓角的縮放、th = 下緣看得到的厚度
enum class Board { Light, Gray, Back };
void board(Board type, const Rect& r, float k, float th, float alpha = 1.f);
// 疊在一起的 n 張板子：畫出最上面那張底下露出來的厚度
void pile(Board type, const Rect& r, int n);
void back(const Rect& r);                                            // 牌背
}  // namespace puzzleart

#endif
