#ifndef CARDART_H
#define CARDART_H

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>
#include <string>

// Trio 的牌面：啟動時把 assets/trio/ 的插畫做成牌（圓角、白邊），遊戲中直接貼圖
class CardArt {
public:
    static const int TW = 240;   // 貼圖尺寸（卡牌比例 1 : 1.4）
    static const int TH = 336;

    ~CardArt();
    void build();
    void destroy();

    ALLEGRO_BITMAP* face(int v) const { return (v >= 1 && v <= 12) ? faces[v] : backBmp; }
    ALLEGRO_BITMAP* back() const { return backBmp; }
    ALLEGRO_BITMAP* glow() const { return glowBmp; }   // 卡牌形狀的柔光（用於高亮 / 陰影）
    ALLEGRO_BITMAP* dot() const { return dotBmp; }     // 圓形柔光（粒子 / 聚光燈）

    static ALLEGRO_COLOR color(int v);                 // 數字主色
    static ALLEGRO_COLOR darker(int v, float k);       // 調暗的數字主色

private:
    ALLEGRO_BITMAP* faces[13] = {};
    ALLEGRO_BITMAP* backBmp = nullptr;
    ALLEGRO_BITMAP* glowBmp = nullptr;
    ALLEGRO_BITMAP* dotBmp = nullptr;
};

#endif
