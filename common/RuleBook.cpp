#include "RuleBook.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/SoundCenter.h"
#include "TableArt.h"

using namespace gfx;
using namespace tableart;

namespace {
const ALLEGRO_COLOR SUB = rgb(78, 62, 48);   // 紙上的次要文字
}

void RuleBook::open(int p) {
    if (pages.empty()) return;
    if (p >= 0) page = std::clamp(p, 0, (int)pages.size() - 1);
    opened = true;
    t = 0;
}

void RuleBook::update(double dt) { t += (float)dt; }

Rect RuleBook::prevRect() const {
    Rect P = paperRect();
    return {P.x + 56, P.y + P.h - 62, 120, 38};
}
Rect RuleBook::nextRect() const {
    Rect P = paperRect();
    return {P.x + P.w - 176, P.y + P.h - 62, 120, 38};
}
Rect RuleBook::closeRect() const {
    Rect P = paperRect();
    return {P.x + P.w - 140, P.y + 30, 84, 36};
}

void RuleBook::turn(int d) {
    int np = std::clamp(page + d, 0, (int)pages.size() - 1);
    if (np != page) {
        page = np;
        t = 0;
        SoundCenter::get().play(SoundFX::Flip, 0.5f);
    }
}

bool RuleBook::onMouseDown(float x, float y) {
    if (!opened) return false;
    if (closeRect().contains(x, y) || !paperRect().contains(x, y)) close();
    else if (prevRect().contains(x, y)) turn(-1);
    else if (nextRect().contains(x, y)) turn(+1);
    return true;
}

bool RuleBook::onKey(int k) {
    if (!opened) return false;
    if (k == ALLEGRO_KEY_ESCAPE || k == ALLEGRO_KEY_H) close();
    else if (k == ALLEGRO_KEY_LEFT) turn(-1);
    else if (k == ALLEGRO_KEY_RIGHT || k == ALLEGRO_KEY_SPACE || k == ALLEGRO_KEY_ENTER) turn(+1);
    return true;
}

void RuleBook::draw() {
    if (!opened) return;
    auto& fc = FontCenter::get();
    auto& dc = DataCenter::get();
    Rect P = paperRect();
    al_draw_filled_rectangle(0, 0, DataCenter::W, DataCenter::H, rgba(0, 0, 0, 0.62f));
    sheetPanel(P);

    const Page& pg = pages[page];
    float L = P.x + 56, R = P.x + P.w - 56;
    spaced(fc[FontRole::Tiny], SUB, L, P.y + 40, 0, "規則", 6);
    al_draw_text(fc[FontRole::SerifTiny], SUB, L + 52, P.y + 41, 0,
                 (std::to_string(page + 1) + " / " + std::to_string(pages.size())).c_str());
    bool hc = closeRect().contains(dc.mouseX, dc.mouseY);
    button(closeRect(), "關閉", hc, false, true, true);
    al_draw_text(fc[FontRole::HeadingBig], ink(), L, P.y + 70, 0, pg.title.c_str());
    al_draw_line(L, P.y + 126, R, P.y + 126, accent(), 2);

    // 圖例 + 文字
    Rect art = pg.wide ? Rect{L, P.y + 150, R - L, 290} : Rect{L, P.y + 150, 410, 400};
    if (pg.art) pg.art(art);
    float tx = pg.wide ? L : L + 450, tw = pg.wide ? R - L : R - (L + 450);
    float ty = pg.wide ? P.y + 466 : P.y + 160;
    std::string para;
    auto flush = [&](const std::string& s) {
        for (auto& line : wrap(fc[FontRole::Small], s, tw)) {
            al_draw_text(fc[FontRole::Small], ink(), tx, ty, 0, line.c_str());
            ty += 32;
        }
        ty += 12;
    };
    for (char ch : pg.text) {
        if (ch == '\n') { flush(para); para.clear(); }
        else para += ch;
    }
    if (!para.empty()) flush(para);

    // 頁尾：翻頁與頁碼點
    float fy = P.y + P.h - 52;
    if (page > 0) {
        bool h = prevRect().contains(dc.mouseX, dc.mouseY);
        button(prevRect(), "上一頁", h, false, true, true);
    }
    if (page + 1 < (int)pages.size()) {
        bool h = nextRect().contains(dc.mouseX, dc.mouseY);
        button(nextRect(), "下一頁", h, true, true, true);
    }
    int n = (int)pages.size();
    for (int i = 0; i < n; ++i) {
        float x = P.cx() + (i - (n - 1) / 2.f) * 16;
        if (i == page) al_draw_filled_circle(x, fy + 11, 4.5f, accent());
        else al_draw_circle(x, fy + 11, 3, rgba(52, 48, 44, 0.5f), 1.2f);
    }
}
