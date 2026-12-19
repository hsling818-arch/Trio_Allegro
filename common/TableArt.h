#ifndef TABLEART_H
#define TABLEART_H

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>
#include <string>
#include "../core/Draw.h"

// 桌面材質與共用的視覺語言（和風、明亮、簡約、細線）
// 材質都是啟動時用程式「算」出來的點陣圖，存進 ImageCenter 共用
// 配色比例 60-30-10：檜木與紙（60）、榻榻米與藍染（30）、黃銅點綴（10）
namespace tableart {

// ---- 配色（依「用途」命名，換主題只要改 TableArt.cpp 這幾行）----
ALLEGRO_COLOR textMain();   // 主要文字：胡桃木深棕（比純黑柔和）
ALLEGRO_COLOR textSub();    // 次要文字
ALLEGRO_COLOR line(float a);// 細線／外框（主要文字色 + 透明度）
ALLEGRO_COLOR brass();      // 點綴色：只用在「玩家可以按」的地方
ALLEGRO_COLOR ink();        // 紙上的墨色
ALLEGRO_COLOR warn();       // 扣分
ALLEGRO_COLOR indigo();     // 藍染（榻榻米邊、強調）
ALLEGRO_COLOR washi(float a = 1);   // 和紙白（浮動面板）

void buildTextures();                       // 產生紙紋、牆面、陰影圖層（只做一次）
void paper(const Rect& r, float alpha = 1); // 在卡片上疊一層紙張纖維
void hairline(const Rect& r, ALLEGRO_COLOR c, float rad = 2);
// 米色厚紙板：開始畫面、規則書、計分紙都用同一種面板
void sheetPanel(const Rect& r);
// 有厚度的按鈕。filled = 填滿代表色（選中的選項、最主要的按鈕）
void button(const Rect& r, const std::string& label, bool hover, bool filled, bool enabled, bool small);
void setAccent(ALLEGRO_COLOR c);            // 這款遊戲的代表色（開始畫面的小標、選中的按鈕）
ALLEGRO_COLOR accent();
// 「方塊計畫」標誌：2×2 方格，三格實心排成 L、一格空心 →「把缺的那塊補上」
void blockMark(float x, float y, float size, ALLEGRO_COLOR c);
void arrow(float x1, float y1, float x2, float y2, ALLEGRO_COLOR c);    // 細線箭頭
// 字距加寬的文字（英文標題、小標籤用）
void spaced(ALLEGRO_FONT* f, ALLEGRO_COLOR c, float x, float y, int align, const std::string& s, float spacing);

// 柔和陰影：先把物體輪廓用黑色畫到 1/4 解析度的圖層，再放大貼回來 → 邊緣自然模糊
//   shadow.begin();  ...用黑色畫輪廓...  shadow.end(0.4f);
class ShadowLayer {
public:
    void begin();
    void end(float alpha);

private:
    ALLEGRO_BITMAP* prev = nullptr;
};

}  // namespace tableart

// 細線按鈕：繼承 Button，只改畫法（多型：Scene 照樣呼叫 draw()）
class LineButton : public Button {
public:
    using Button::Button;
    void draw() override;
    bool small = false;     // 小一號（規則、選單）
    bool primary = false;   // 最主要的按鈕（開始遊戲、再玩一次）：填滿代表色
};

#endif
