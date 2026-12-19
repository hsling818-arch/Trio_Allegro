#ifndef TRADERART_H
#define TRADERART_H

#include "../core/Draw.h"
#include "TraderGame.h"

// 期貨商人的配件：圖片都在 assets/trader/
namespace traderart {

// ---- 籌碼：kind 0~4 = 貨物，5 = 銀元 ----
ALLEGRO_COLOR goodColor(int kind);
float chipThickness(float r);                // 一枚籌碼多厚
void chip(float x, float y, float r, int kind, int count = 1, float alpha = 1);   // 疊 count 枚，(x, y) = 最下面的中心
void goodIcon(int kind, float x, float y, float s, float alpha = 1);

// ---- 卡片 ----
void card(const Rect& r, const ShopCard& c, float alpha = 1);
void cardBack(const Rect& r, int tier, float alpha = 1);
void deck(const Rect& r, int tier, int count);        // 牌堆：張數越多越厚
void buyer(const Rect& r, const Buyer& b, float alpha = 1);

void background();
void paper(Rect r);                          // 手牌區的米色紙墊
void mark(float x, float y, float size);     // 標誌

}  // namespace traderart

#endif