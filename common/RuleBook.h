#ifndef RULEBOOK_H
#define RULEBOOK_H

#include <functional>
#include <string>
#include <vector>
#include "../core/Draw.h"
#include "../core/Object.h"

// 分頁的規則書。這裡處理紙張、翻頁、關閉；每款遊戲繼承它，用 addPage() 放自己的內容
class RuleBook : public Object {
public:
    using Art = std::function<void(const Rect&)>;   // 在指定範圍裡畫這一頁的圖例

    void open(int page = -1);        // -1 = 打開上次看的那一頁
    void close() { opened = false; }
    bool isOpen() const { return opened; }
    void update(double dt) override;
    void draw() override;
    bool onMouseDown(float x, float y);   // 有處理就回傳 true
    bool onKey(int keycode);

protected:
    struct Page {
        std::string title;
        std::string text;
        Art art;
        bool wide = false;           // 寬版：圖在上、文字在下；否則圖在左、文字在右
    };
    void addPage(Page p) { pages.push_back(std::move(p)); }
    float t = 0;                     // 這一頁打開了多久（圖例動畫用）

private:
    std::vector<Page> pages;
    int page = 0;
    bool opened = false;

    Rect paperRect() const { return {220, 36, 840, 648}; }
    Rect prevRect() const;
    Rect nextRect() const;
    Rect closeRect() const;
    void turn(int d);
};

#endif
