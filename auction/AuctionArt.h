#ifndef AUCTIONART_H
#define AUCTIONART_H

#include <string>
#include "../core/Draw.h"

// 房產拍賣會的配件：圖片都在 assets/auction/
namespace auctionart {

// ---- 卡片 ----
void deed(const Rect& r, int v, float alpha = 1);          // 房產卡 1～30 號
void deedBack(const Rect& r, float alpha = 1);             // 房產卡背面
void deedMini(const Rect& r, int v);                       // 電腦座位上的小卡
void cheque(const Rect& r, int amount, float alpha = 1);   // 支票
void chequeBack(const Rect& r, float alpha = 1);
ALLEGRO_COLOR tierColor(int v);                            // 房子等級的顏色（每 5 號一級）

// ---- 道具 ----
void coin(float x, float y, float r, int count = 1, float alpha = 1);   // 疊 count 枚，(x, y) = 最下面的中心
void gavel(float x, float y, float s, float angle);                     // 拍賣槌
// 號碼牌：(x, y) = 握把底端，tilt = 傾斜角度；hint = true 數字畫淡一點（提示最低價）
void paddle(float x, float y, float s, int amount, float tilt = 0, float alpha = 1, bool hint = false);
void paddleFace(float x, float y, float s, float tilt, float& fx, float& fy, float& fr);   // 圓牌面的中心與半徑
void lectern(float x, float y, float s);                                // 講台：(x, y) = 底部中央
float lecternHeight(float s);
void background();
void mark(float x, float y, float size);                                // 標誌

// ---- 文字（思源宋體），y = 文字的中心高度 ----
void text(float px, bool bold, ALLEGRO_COLOR c, float x, float y, int flags, const std::string& s);
ALLEGRO_FONT* font(int px, bool bold);

}  // namespace auctionart

#endif