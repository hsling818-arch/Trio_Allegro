#ifndef TURTLEART_H
#define TURTLEART_H

#include <string>
#include <vector>
#include "../core/Draw.h"

// 龜龜賽跑的配件：圖片都在 assets/turtle/
namespace turtleart {

ALLEGRO_COLOR color(int turtle);            // 5 隻烏龜的顏色
ALLEGRO_COLOR playerColor(int player);      // 玩家的顏色（卡背、印章、荷葉）
const char* playerSeal(int player);         // 玩家的印章字：你、1、2、3

// ---- 烏龜：(x, y) = 腳底中心 ----
void turtle(float x, float y, float s, int c, bool faceLeft, float alpha = 1);
void turtleStack(float x, float y, float s, const std::vector<int>& ids, bool faceLeft);   // ids 由下往上
float stackStep(float s);                   // 疊一層要往上移多少
void turtleShadow(float x, float y, float s);

// ---- 骰子與骰筒 ----
void die(float x, float y, float size, int c, int pips);
void shaker(float x, float y, float s, float tilt, const std::vector<int>& inside);   // 底部中心在 (x, y)；inside = 筒裡剩下的骰子

// ---- 下注 ----
void legTile(const Rect& r, int c, int value);       // 單段下注木牌
void raceCard(const Rect& r, int c, int player);     // 終局下注卡（正面）
void cardBack(const Rect& r, int player);            // 終局下注卡（背面）
void raceMat(const Rect& r, bool winner);            // 冠軍／墊底的放牌墊
Rect raceSlot(const Rect& mat);                      // 墊子上放第一張卡的位置
void playerMat(const Rect& r, int player, bool active);
void coin(float x, float y, float r);

// ---- 池塘 ----
void background();
void stone(float cx, float cy, float w, float h, unsigned seed);   // 踏腳石
void tray(float cx, float cy, float w);                            // 放骰子的石盤
// 觀眾板：face > 0 荷葉（+1），face < 0 爛泥（-1）；owner = 主人（-1 = 不蓋印章）；dir = 前進的方向（弧度）
void spectator(float x, float y, float r, int face, int owner, float alpha = 1, float dir = 0);

void seal(float x, float y, float size, int player, bool active);  // 玩家的印章
void mark(float x, float y, float size, ALLEGRO_COLOR c);          // 標誌

}  // namespace turtleart

#endif