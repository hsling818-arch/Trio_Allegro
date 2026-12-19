#include "HubScene.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"
#include "../core/SoundCenter.h"
#include "../common/TableArt.h"

using namespace gfx;
using namespace tableart;

// 一點透視：把 (x, y, z) 投影到螢幕
// x、y 是櫃子正面（z = 0）上的螢幕座標，z 越大越往櫃子裡面，看起來越小、越靠近消失點
namespace persp {
const float VPX = 640, VPY = 170;   // 消失點：眼睛比盒子頂端高一點 → 看得到盒子的頂面
const float F = 700;                // 焦距：越小透視越強
float scale(float z) { return F / (F + z); }
void proj(float x, float y, float z, float& sx, float& sy) {
    float s = scale(z);
    sx = VPX + (x - VPX) * s;
    sy = VPY + (y - VPY) * s;
}

// 一個面（四個 3D 角點、各自的顏色 → 顏色會平滑漸層，像打光）
void face(const float p[4][3], const ALLEGRO_COLOR c[4]) {
    ALLEGRO_VERTEX v[4];
    for (int i = 0; i < 4; ++i) {
        proj(p[i][0], p[i][1], p[i][2], v[i].x, v[i].y);
        v[i].z = 0; v[i].u = v[i].v = 0;
        v[i].color = c[i];
    }
    al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_FAN);
}
void face(const float p[4][3], ALLEGRO_COLOR c) {
    ALLEGRO_COLOR cs[4] = {c, c, c, c};
    face(p, cs);
}

// 長方體：只畫看得到的側面（上／下／左／右），正面另外畫
void cuboidSides(float x0, float y0, float x1, float y1, float z0, float z1, ALLEGRO_COLOR side, ALLEGRO_COLOR top) {
    if (y0 > VPY) { float p[4][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}}; face(p, top); }
    if (y1 < VPY) { float p[4][3] = {{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}}; face(p, side); }
    if (x0 > VPX) { float p[4][3] = {{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}; face(p, side); }
    if (x1 < VPX) { float p[4][3] = {{x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}}; face(p, side); }
}

// 落在格子底板上的柔影
void floorShadow(float x0, float x1, float y, float z0, float z1, float a) {
    for (int i = 3; i >= 1; --i) {
        float g = i * 5.f;
        float p[4][3] = {{x0 - g, y, z0 - g * 0.5f}, {x1 + g + 4, y, z0 - g * 0.5f}, {x1 + g + 4, y, z1 + g}, {x0 - g, y, z1 + g}};
        face(p, rgba(50, 32, 16, a / 3));
    }
}
}  // namespace persp

// 櫃子的幾何：牆上一個木格子
namespace {
const float D = 250;                          // 格子深度
const Rect CUBBY = {396, 140, 488, 440};      // 格子開口（內側）
const float FRAME = 20;                       // 木框厚度

// 格子的內部：後板、頂、底、左右板（靠外亮、靠內暗 → 有深度）
void compartment(const Rect& r) {
    using namespace persp;
    float x0 = r.x, x1 = r.x + r.w, y0 = r.y, y1 = r.y + r.h;
    ALLEGRO_COLOR out = rgb(214, 190, 152), in = rgb(170, 146, 112), dark = rgb(150, 126, 96), floorLit = rgb(232, 212, 178);
    { float p[4][3] = {{x0, y0, D}, {x1, y0, D}, {x1, y1, D}, {x0, y1, D}}; face(p, rgb(186, 162, 126)); }   // 後板
    if (y0 < VPY) { float p[4][3] = {{x0, y0, 0}, {x1, y0, 0}, {x1, y0, D}, {x0, y0, D}}; ALLEGRO_COLOR c[4] = {in, in, dark, dark}; face(p, c); }
    if (y1 > VPY) { float p[4][3] = {{x0, y1, 0}, {x1, y1, 0}, {x1, y1, D}, {x0, y1, D}}; ALLEGRO_COLOR c[4] = {floorLit, floorLit, in, in}; face(p, c); }
    if (x0 < VPX) { float p[4][3] = {{x0, y0, 0}, {x0, y0, D}, {x0, y1, D}, {x0, y1, 0}}; ALLEGRO_COLOR c[4] = {out, in, in, out}; face(p, c); }
    if (x1 > VPX) { float p[4][3] = {{x1, y0, 0}, {x1, y0, D}, {x1, y1, D}, {x1, y1, 0}}; ALLEGRO_COLOR c[4] = {in, dark, dark, in}; face(p, c); }
}

}  // namespace

// ----- GameBox -----
GameBox::GameBox(Rect r, std::string image, ALLEGRO_COLOR side, ALLEGRO_COLOR top, std::function<void()> onEnter)
    : spine(std::move(image)), x(r.x), y(r.y), w(r.w), h(r.h), side(side), top(top), onEnter(std::move(onEnter)) {}

float GameBox::z() const {
    float pull = pullT < 0 ? 0 : pullT / PULL_TIME;
    return restZ - 46 * hoverT - 520 * pull * pull;   // 滑出一點 → 整盒抽出來
}

bool GameBox::hit(float mx, float my) const {
    float ax, ay, bx, by;
    persp::proj(x, y, z(), ax, ay);
    persp::proj(x + w, y + h, z(), bx, by);
    return mx >= ax && mx <= bx && my >= ay && my <= by;
}

void GameBox::update(double dt) {
    auto& dc = DataCenter::get();
    bool hov = focused || hit(dc.mouseX, dc.mouseY);
    hoverT += ((hov ? 1.f : 0.f) - hoverT) * (float)(1 - std::exp(-dt * 9));
    if (pullT >= 0) {
        pullT += (float)dt;
        if (pullT >= PULL_TIME && !entered) { entered = true; if (onEnter) onEnter(); }
    }
}

void GameBox::draw() {
    using namespace persp;
    float z0 = z(), z1 = z0 + depth;
    floorShadow(x, x + w, y + h, std::max(z0, 0.f), std::max(z1, 0.f), 0.3f);
    cuboidSides(x, y, x + w, y + h, z0, z1, side, top);

    // 正面（書背）：用變換把圖案畫進投影後的矩形（同一個 z → 只是等比縮放）
    float ax, ay;
    proj(x, y, z0, ax, ay);
    float s = scale(z0);
    ALLEGRO_TRANSFORM t, saved;
    al_copy_transform(&saved, al_get_current_transform());
    al_identity_transform(&t);
    al_scale_transform(&t, s, s);
    al_translate_transform(&t, ax, ay);
    al_compose_transform(&t, &saved);
    al_use_transform(&t);
    image(ImageCenter::get().get(spine), {0, 0, w, h});
    al_draw_filled_rectangle(0, 0, w, 1.5f, rgba(255, 255, 255, 0.3f));   // 上緣受光
    if (hoverT > 0.05f) al_draw_rectangle(-2.5f, -2.5f, w + 2.5f, h + 2.5f, withAlpha(brass(), hoverT), 1.5f);
    al_use_transform(&saved);
}

// ----- HubScene -----
HubScene::HubScene() {
    buildTextures();
    // 五盒並排，高度稍微不同比較自然。後面依序是：書背的圖、盒子側面和頂面的顏色、點了要進去的遊戲
    const float floorY = CUBBY.y + CUBBY.h, W = 84, GAP = 11, X = 640 - (5 * W + 4 * GAP) / 2;
    auto slot = [&](int i, float h) { return Rect{X + i * (W + GAP), floorY - h, W, h}; };
    addBox(slot(0, 376), "assets/trio/spine.png", rgb(26, 12, 32), rgb(58, 34, 70), createTrioScene);
    addBox(slot(1, 364), "assets/workshop/spine.png", rgb(214, 206, 190), rgb(236, 230, 218), createWorkshopScene);
    addBox(slot(2, 372), "assets/turtle/spine.png", rgb(14, 62, 78), rgb(40, 118, 136), createTurtleScene);
    addBox(slot(3, 368), "assets/trader/spine.png", rgb(10, 20, 36), rgb(30, 46, 72), createTraderScene);
    addBox(slot(4, 374), "assets/auction/spine.png", rgb(44, 8, 16), rgb(96, 28, 38), createAuctionScene);

    auto quit = std::make_unique<LineButton>(Rect{1140, 662, 116, 34}, "離開", [] { DataCenter::get().quit = true; });
    quit->small = true;
    buttons.push_back(quit.get());
    objects.push_back(std::move(quit));
}

void HubScene::addBox(Rect r, const char* spine, ALLEGRO_COLOR side, ALLEGRO_COLOR top, std::unique_ptr<Scene> (*create)()) {
    auto box = std::make_unique<GameBox>(r, spine, side, top, [create] { DataCenter::get().changeScene(create()); });
    boxes.push_back(box.get());
    objects.push_back(std::move(box));
}

void HubScene::update(double dt) {
    for (auto& o : objects) o->update(dt);
}

void HubScene::drawShelf() {
    // 外框：檜木色 ＋ 落在牆上的影子
    float fx0 = CUBBY.x - FRAME, fy0 = CUBBY.y - FRAME, fx1 = CUBBY.x + CUBBY.w + FRAME, fy1 = CUBBY.y + CUBBY.h + FRAME;
    for (int i = 10; i >= 1; --i)
        al_draw_filled_rounded_rectangle(fx0 + 8 - i * 1.5f, fy0 + 14 - i * 0.6f, fx1 + 8 + i * 1.5f, fy1 + 16 + i * 1.6f, i, i,
                                         rgba(60, 40, 20, 0.022f));
    // 框用單一木色 + 由上往下的漸層（避免木紋接縫剛好穿過框）
    ALLEGRO_VERTEX v[4] = {{fx0, fy0, 0, 0, 0, rgb(232, 212, 178)}, {fx1, fy0, 0, 0, 0, rgb(232, 212, 178)},
                           {fx1, fy1, 0, 0, 0, rgb(210, 186, 148)}, {fx0, fy1, 0, 0, 0, rgb(210, 186, 148)}};
    al_draw_prim(v, nullptr, nullptr, 0, 4, ALLEGRO_PRIM_TRIANGLE_FAN);
    al_draw_line(fx0, fy0 + 0.5f, fx1, fy0 + 0.5f, rgba(255, 255, 255, 0.45f), 1);   // 上緣受光
    al_draw_line(fx0, fy1 - 0.5f, fx1, fy1 - 0.5f, rgba(60, 40, 20, 0.25f), 1);
    compartment(CUBBY);
    al_draw_line(CUBBY.x, CUBBY.y + CUBBY.h + 0.5f, CUBBY.x + CUBBY.w, CUBBY.y + CUBBY.h + 0.5f, rgba(255, 255, 255, 0.25f), 1);
}

void HubScene::draw() {
    al_draw_bitmap(ImageCenter::get().find("hub:wall"), 0, 0, 0);
    drawShelf();
    // 盒子的畫法順序（畫家演算法）：
    //   1. 被滑出／抽出的那盒最後畫（在最前面）
    //   2. 其他的從「離消失點最遠」的開始畫：外側盒子露出的側面會往中間縮，要被靠中間的盒子蓋住
    std::vector<GameBox*> order = boxes;
    std::stable_sort(order.begin(), order.end(), [](GameBox* a, GameBox* b) {
        float ka = a->pullProgress() + (a->isHot() ? 0.5f : 0.f), kb = b->pullProgress() + (b->isHot() ? 0.5f : 0.f);
        if (ka != kb) return ka < kb;
        return std::fabs(a->centerX() - persp::VPX) > std::fabs(b->centerX() - persp::VPX);
    });
    for (auto* b : order) b->draw();
    for (auto* b : buttons) b->draw();

    // 抽出盒子時，畫面漸漸淡成白色 → 換場景
    float p = 0;
    for (auto* b : boxes) p = std::max(p, b->pullProgress());
    if (p > 0.4f) al_draw_filled_rectangle(0, 0, DataCenter::W, DataCenter::H, washi(std::min(1.f, (p - 0.4f) / 0.6f)));
}

void HubScene::onMouseDown(float x, float y, int button) {
    if (button != 1) return;
    for (auto* b : boxes)
        if (b->pullProgress() > 0) return;   // 正在抽出時不接受點擊
    for (auto* b : boxes)
        if (b->hit(x, y)) { SoundCenter::get().play(SoundFX::Flip); b->pull(); return; }
    for (auto* b : buttons)
        if (b->handleClick(x, y)) { SoundCenter::get().play(SoundFX::Click); return; }
}

void HubScene::onKey(int keycode) {
    if (keycode == ALLEGRO_KEY_ESCAPE) { DataCenter::get().quit = true; return; }
    if (keycode == ALLEGRO_KEY_LEFT || keycode == ALLEGRO_KEY_RIGHT) {
        int n = (int)boxes.size();
        focus = (focus < 0) ? 0 : (focus + (keycode == ALLEGRO_KEY_RIGHT ? 1 : n - 1)) % n;
        for (int i = 0; i < n; ++i) boxes[i]->focused = (i == focus);
        SoundCenter::get().play(SoundFX::Hover);
    }
    if (keycode >= ALLEGRO_KEY_1 && keycode <= ALLEGRO_KEY_5) boxes[keycode - ALLEGRO_KEY_1]->pull();
    if ((keycode == ALLEGRO_KEY_ENTER || keycode == ALLEGRO_KEY_SPACE) && focus >= 0) {
        SoundCenter::get().play(SoundFX::Flip);
        boxes[focus]->pull();
    }
}

std::unique_ptr<Scene> createHubScene() {
    SoundCenter::get().music(SoundFX::HubMusic);   // 每款遊戲一首主題曲
    return std::make_unique<HubScene>();
}
