#ifndef HUBSCENE_H
#define HUBSCENE_H

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "../core/Draw.h"
#include "../core/Object.h"
#include "../core/Scene.h"

// 櫃子上的一盒遊戲（3D 長方體）
// 滑鼠移上去：盒子從櫃子裡滑出來一點；點擊：整盒被抽出來 → 進入遊戲
// 座標：x、y 是「櫃子正面那一層」的螢幕座標，z 是往櫃子裡面的深度
class GameBox : public Object {
public:
    GameBox(Rect r, std::string image, ALLEGRO_COLOR side, ALLEGRO_COLOR top, std::function<void()> onEnter);
    void update(double dt) override;
    void draw() override;
    bool hit(float mx, float my) const;          // 滑鼠是否在盒子正面上
    void pull() { if (pullT < 0) pullT = 0; }    // 開始抽出
    float pullProgress() const { return pullT < 0 ? 0 : pullT / PULL_TIME; }
    bool isHot() const { return hoverT > 0.5f; }
    float centerX() const { return x + w / 2; }
    bool focused = false;                        // 鍵盤選中

private:
    std::string spine;                           // 書背的圖
    static constexpr float PULL_TIME = 0.6f;
    float x, y, w, h, depth = 220, restZ = 0;   // 像書一樣立著：我們看到的是窄窄的側邊（書背），盒子往櫃子裡很深
                                                // 平常貼齊櫃子前緣（縮放剛好 1，書背文字最清楚）
    ALLEGRO_COLOR side, top;
    std::function<void()> onEnter;
    float hoverT = 0, pullT = -1;
    bool entered = false;
    float z() const;                             // 目前的深度（越小越靠近玩家）
};

// ----- HubScene：桌遊合集 — 一座放著遊戲盒的木櫃 -----
class HubScene : public Scene {
public:
    HubScene();
    void update(double dt) override;
    void draw() override;
    void onMouseDown(float x, float y, int button) override;
    void onKey(int keycode) override;
    bool isGame() const override { return false; }

private:
    std::vector<std::unique_ptr<Object>> objects;   // 所有畫面物件（多型）
    std::vector<GameBox*> boxes;                    // 指向 objects 裡的遊戲盒
    std::vector<Button*> buttons;
    int focus = -1;
    void addBox(Rect r, const char* spine, ALLEGRO_COLOR side, ALLEGRO_COLOR top, std::unique_ptr<Scene> (*create)());
    void drawShelf();
};

#endif
