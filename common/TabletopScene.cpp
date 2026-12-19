#include "TabletopScene.h"
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include "../core/Config.h"
#include "../core/DataCenter.h"
#include "../core/FontCenter.h"
#include "../core/ImageCenter.h"
#include "../core/SoundCenter.h"

using namespace gfx;
using namespace tableart;

namespace {
void goHub() { DataCenter::get().changeScene(createHubScene()); }

// 在這個範圍內，DataCenter 的滑鼠座標暫時換成「桌面座標」，離開範圍時自動還原（RAII）
// 這樣桌上的按鈕、懸停判斷都不用知道桌子是斜的
struct MouseOnTable {
    float rawX, rawY;
    bool on;
    MouseOnTable(bool enable, void (*conv)(float, float, float&, float&)) : on(enable) {
        auto& dc = DataCenter::get();
        rawX = dc.mouseX;
        rawY = dc.mouseY;
        if (on) conv(rawX, rawY, dc.mouseX, dc.mouseY);
    }
    ~MouseOnTable() {
        if (on) { DataCenter::get().mouseX = rawX; DataCenter::get().mouseY = rawY; }
    }
};

// 說明文字：平放在真正的滑鼠旁邊（不跟著桌面傾斜）
void drawTip(const std::string& s) {
    auto& dc = DataCenter::get();
    ALLEGRO_FONT* f = FontCenter::get()[FontRole::Body];
    float w = al_get_text_width(f, s.c_str()) + 24, h = 30;
    float x = std::min(dc.mouseX + 16, DataCenter::W - w - 8), y = dc.mouseY - h - 12;
    al_draw_filled_rounded_rectangle(x + 2, y + 4, x + w + 2, y + h + 4, 7, 7, rgba(40, 26, 12, 0.25f));
    al_draw_filled_rounded_rectangle(x, y, x + w, y + h, 7, 7, rgb(255, 250, 238));
    al_draw_rounded_rectangle(x, y, x + w, y + h, 7, 7, rgb(104, 76, 50), 1.5f);
    al_draw_text(f, textMain(), x + 12, y + 5, 0, s.c_str());
}
}  // namespace

// ----- 建構：開始畫面、遊戲中、計分紙的共用按鈕 -----
TabletopScene::TabletopScene(std::unique_ptr<RuleBook> rb, Title t, std::vector<Option> opts)
    : rules(std::move(rb)), title(std::move(t)), options(std::move(opts)) {
    buildTextures();
    setAccent(title.accent);

    // ---- 開始畫面：每排選項一組按鈕 ----
    bool compact = options.size() > 1;
    for (int i = 0; i < (int)options.size(); ++i) {
        std::vector<LineButton*> row;
        float y = optionLabelY(i) + (compact ? 22 : 28), h = compact ? 36.f : 40.f;
        for (int k = 0; k < (int)options[i].names.size(); ++k) {
            int* v = options[i].value;
            auto b = std::make_unique<LineButton>(Rect{120 + k * 104.f, y, 92, h}, options[i].names[k], [v, k] { *v = k; });
            row.push_back(b.get());
            setupButtons.push_back(std::move(b));
        }
        optionButtons.push_back(row);
    }
    auto go = std::make_unique<LineButton>(Rect{120, 536, 404, 52}, "開始遊戲", [this] { startGame(); });
    go->primary = true;
    setupButtons.push_back(std::move(go));
    auto q = std::make_unique<LineButton>(Rect{120, 610, 196, 36}, "快速上手", [this] { rules->open(0); });
    auto r1 = std::make_unique<LineButton>(Rect{328, 610, 196, 36}, "完整規則", [this] { rules->open(1); });
    auto h1 = std::make_unique<LineButton>(Rect{1140, 662, 116, 34}, "回到合集", goHub);
    q->small = r1->small = h1->small = true;
    setupButtons.push_back(std::move(q));
    setupButtons.push_back(std::move(r1));
    setupButtons.push_back(std::move(h1));

    // ---- 遊戲中：右下角的「規則」「回到合集」----
    addPlayButton({1000, 664, 118, 32}, "規則", [this] { rules->open(); }, true);
    addPlayButton({1130, 664, 118, 32}, "回到合集", goHub, true);

    // ---- 計分紙 ----
    overButtons.push_back(std::make_unique<LineButton>(Rect{466, 574, 168, 46}, "再玩一次", [this] { startGame(); }));
    overButtons.back()->primary = true;
    overButtons.push_back(std::make_unique<LineButton>(Rect{646, 574, 168, 46}, "回到合集", goHub));
}

LineButton* TabletopScene::addPlayButton(Rect r, const std::string& label, std::function<void()> onClick, bool small) {
    auto b = std::make_unique<LineButton>(r, label, std::move(onClick));
    b->small = small;
    LineButton* p = b.get();
    playButtons.push_back(std::move(b));
    return p;
}

// ----- 流程 -----
void TabletopScene::startGame() {
    phase = Phase::Play;
    steps.clear();
    stepStarted = false;
    fx.clear();
    rules->close();
    bannerT = bannerDur = 0;
    newGame();   // 子類別：建立這一局
}

void TabletopScene::showBanner(const std::string& s, float dur) {
    banner = s;
    bannerT = 0;
    bannerDur = dur;
}

void TabletopScene::finishGame() {
    phase = Phase::Over;
    config::autoPlay = config::fastForward = false;
    onGameOver();
    rules->close();
    ScoreSheet sheet;
    fillScoreSheet(sheet);
    if (sheet.win) {
        spawnConfetti(fx, 640, 200, 90, 1.1f);
        SoundCenter::get().play(SoundFX::Win);
    } else {
        SoundCenter::get().play(SoundFX::Fail);
    }
}

// 斜放的桌面：螢幕座標 ↔ 桌面座標
// 桌面以下緣為軸往後倒 TILT_DEG 度；下緣剛好 1:1 對齊螢幕下緣，越往上越遠、越小
void TabletopScene::screenToTable(float sx, float sy, float& x, float& y) {
    const float W = DataCenter::W, H = DataCenter::H, n = TILT_NEAR;
    const float a = TILT_DEG * (float)ALLEGRO_PI / 180, s = std::sin(a), c = std::cos(a);
    float ux = sx - W / 2, uy = sy - H / 2;
    float dy = (uy - H / 2) / (c + uy * s / n);   // 視線和傾斜平面的交點（解一次方程式）
    float t = 1 - dy * s / n;
    x = ux * t + W / 2;
    y = H + dy;
}

void TabletopScene::drawTiltedLayer() {
    ALLEGRO_BITMAP* layer = ImageCenter::get().find("table:layer");
    const float W = DataCenter::W, H = DataCenter::H, n = TILT_NEAR;
    const float a = TILT_DEG * (float)ALLEGRO_PI / 180, s = std::sin(a), c = std::cos(a);
    const float corner[4][2] = {{0, 0}, {W, 0}, {W, H}, {0, H}};
    ALLEGRO_VERTEX v[4];
    for (int i = 0; i < 4; ++i) {
        float dy = corner[i][1] - H;   // 離下緣多遠（往上為負）
        v[i].x = corner[i][0] - W / 2;
        v[i].y = H / 2 + dy * c;
        v[i].z = -n + dy * s;          // 越上面越遠
        v[i].u = corner[i][0];
        v[i].v = corner[i][1];
        v[i].color = al_map_rgba_f(1, 1, 1, 1);
    }
    ALLEGRO_TRANSFORM proj, view, savedProj, savedView;
    al_copy_transform(&savedProj, al_get_current_projection_transform());
    al_copy_transform(&savedView, al_get_current_transform());
    al_identity_transform(&proj);
    al_perspective_transform(&proj, -W / 2, -H / 2, n, W / 2, H / 2, n * 4);   // 距離 n 的地方剛好 1 像素 = 1 單位
    al_use_projection_transform(&proj);
    al_identity_transform(&view);
    al_use_transform(&view);
    al_draw_prim(v, nullptr, layer, 0, 4, ALLEGRO_PRIM_TRIANGLE_FAN);   // GPU 做透視正確的貼圖
    al_use_projection_transform(&savedProj);
    al_use_transform(&savedView);
}

// ----- update -----
void TabletopScene::update(double dt) {
    float fdt = (float)dt;
    rules->update(dt);
    MouseOnTable onTable(tilted(), &screenToTable);
    for (auto& o : fx) o->update(dt);
    fx.erase(std::remove_if(fx.begin(), fx.end(), [](const std::unique_ptr<Object>& o) { return !o->isAlive(); }), fx.end());
    bannerT += fdt;

    // 依序執行步驟：每一步先做事，再等 dur 秒才換下一步
    if (!steps.empty()) {
        if (!stepStarted) {
            stepStarted = true;
            stepT = 0;
            auto fn = steps.front().run;   // 先複製：執行時可能再 queue 新步驟
            if (fn) fn();
        }
        stepT += fdt;
        if (!steps.empty() && stepT >= steps.front().dur) {
            steps.pop_front();
            stepStarted = false;
        }
    }

    if (config::autoPlay) updateAutoPlay(fdt);
    if (phase == Phase::Setup) {
        for (int i = 0; i < (int)options.size(); ++i)
            for (int k = 0; k < (int)optionButtons[i].size(); ++k) optionButtons[i][k]->selected = (k == *options[i].value);
        return;
    }
    updateTable(fdt);
    if (phase == Phase::Play && steps.empty() && gameOver()) finishGame();
}

// 自動展示：在開始畫面就直接開局；輪到玩家就代替他做一步
void TabletopScene::updateAutoPlay(float dt) {
    if (phase == Phase::Setup) startGame();
    if (phase != Phase::Play || busy() || gameOver() || !myTurn()) return;
    autoT += dt;
    if (autoT < config::autoDelay) return;
    autoT = 0;
    autoMove();
}

// ----- 輸入 -----
void TabletopScene::onMouseDown(float x, float y, int button) {
    if (rules->onMouseDown(x, y)) return;   // 規則書打開時，點擊都給它
    if (phase == Phase::Setup || phase == Phase::Over) {
        auto& list = phase == Phase::Setup ? setupButtons : overButtons;
        if (button == 1)
            for (auto& b : list)
                if (b->handleClick(x, y)) { SoundCenter::get().play(SoundFX::Click, 0.6f); return; }
        return;
    }
    if (tilted()) screenToTable(x, y, x, y);   // 桌上的東西用桌面座標判斷
    MouseOnTable onTable(tilted(), &screenToTable);  // 子類別可能會讀 DataCenter 的滑鼠
    if (button == 1)
        for (auto& b : playButtons)
            if (b->handleClick(x, y)) { SoundCenter::get().play(SoundFX::Click, 0.5f); return; }
    onPlayMouseDown(x, y, button);
}

void TabletopScene::onMouseUp(float x, float y, int button) {
    if (rules->isOpen() || phase != Phase::Play) return;
    if (tilted()) screenToTable(x, y, x, y);
    MouseOnTable onTable(tilted(), &screenToTable);
    onPlayMouseUp(x, y, button);
}

void TabletopScene::onKey(int k) {
    if (rules->onKey(k)) return;
    if (phase == Phase::Setup) {
        Option* last = options.empty() ? nullptr : &options.back();   // ← → 調整最下面那排（難度）
        if (k == ALLEGRO_KEY_ESCAPE) goHub();
        else if (k == ALLEGRO_KEY_ENTER || k == ALLEGRO_KEY_SPACE) startGame();
        else if (last && k == ALLEGRO_KEY_LEFT) *last->value = (*last->value + (int)last->names.size() - 1) % (int)last->names.size();
        else if (last && k == ALLEGRO_KEY_RIGHT) *last->value = (*last->value + 1) % (int)last->names.size();
        else if (k == ALLEGRO_KEY_H) rules->open(0);
        return;
    }
    if (phase == Phase::Over) {
        if (k == ALLEGRO_KEY_ESCAPE) goHub();
        else if (k == ALLEGRO_KEY_ENTER) startGame();
        return;
    }
    if (k == ALLEGRO_KEY_H) { rules->open(); return; }
    onPlayKey(k);
}

// ----- 繪圖 -----
// 分數：一個大的襯線數字 + 字距加寬的小標籤
void TabletopScene::drawScore(float x, float y, int value, const std::string& label, int align) {
    auto& fc = FontCenter::get();
    al_draw_text(fc[FontRole::Serif], textMain(), x, y, align, std::to_string(value).c_str());
    spaced(fc[FontRole::Tiny], textSub(), x, y + 36, align, label, 4);
}

void TabletopScene::drawPlayButtons() {
    for (auto& b : playButtons) b->draw();
}

float TabletopScene::optionLabelY(int i) const {
    int n = (int)options.size();
    if (n <= 1) return 392;
    return 420 - (n - 1 - i) * 74.f;   // 兩排以上：排得緊一點
}

void TabletopScene::drawSetup() {
    auto& fc = FontCenter::get();
    drawBackground();
    drawSetupArt();   // 右半邊：子類別的展示品

    // 左半邊：米色面板上放標誌、標題、選項
    sheetPanel({92, 70, 460, 600});
    drawLogo(122, 96, 54);
    spaced(fc[FontRole::SerifTiny], accent(), 122, 172, 0, title.en, 6);
    al_draw_text(fc[FontRole::Display], textMain(), 118, 200, 0, title.zh.c_str());
    al_draw_line(122, 290, 190, 290, accent(), 3);
    al_draw_text(fc[FontRole::Body], textSub(), 122, 308, 0, title.tagline.c_str());

    float descY = 476;
    for (int i = 0; i < (int)options.size(); ++i) {
        spaced(fc[FontRole::Tiny], textSub(), 122, optionLabelY(i) - (options.size() > 1 ? 4.f : 0.f), 0, options[i].label, 5);
        auto& d = options[i].descs;
        if (!d.empty()) {
            descY = optionLabelY(i) + (options.size() > 1 ? 70.f : 84.f);
            al_draw_text(fc[FontRole::Body], textSub(), 122, descY, 0, d[*options[i].value].c_str());
        }
    }
    for (auto& b : setupButtons) b->draw();
    al_draw_text(fc[FontRole::Tiny], textSub(), 100, 682, 0, "F1 無敵　F2 F3 調速度　F4 自動展示　F5 直接看結局");
}

void TabletopScene::drawBanner() {
    if (bannerT >= bannerDur) return;
    auto& fc = FontCenter::get();
    float a = std::min({1.f, bannerT / 0.3f, (bannerDur - bannerT) / 0.4f});
    float cy = 356;
    al_draw_filled_rectangle(0, cy - 44, DataCenter::W, cy + 44, rgba(253, 247, 233, 0.96f * a));   // 一條紙帶
    al_draw_line(0, cy - 43, DataCenter::W, cy - 43, withAlpha(accent(), a), 3);
    al_draw_line(0, cy + 43, DataCenter::W, cy + 43, withAlpha(accent(), a), 3);
    ALLEGRO_FONT* f = fc[FontRole::HeadingBig];
    float w = al_get_text_width(f, banner.c_str());
    float grow = easeOut(std::min(1.f, bannerT / 0.5f)) * 70;
    al_draw_line(640 - w / 2 - 24 - grow, cy, 640 - w / 2 - 24, cy, withAlpha(brass(), a), 1);
    al_draw_line(640 + w / 2 + 24, cy, 640 + w / 2 + 24 + grow, cy, withAlpha(brass(), a), 1);
    al_draw_text(f, withAlpha(textMain(), a), 640, cy - al_get_font_line_height(f) / 2.f - 2, ALLEGRO_ALIGN_CENTRE, banner.c_str());
}

void TabletopScene::drawScoreSheet() {
    auto& fc = FontCenter::get();
    ScoreSheet sheet;
    fillScoreSheet(sheet);
    al_draw_filled_rectangle(0, 0, DataCenter::W, DataCenter::H, rgba(60, 44, 30, 0.35f));   // 整個桌面稍微暗下來
    Rect p = {450, 48, 380, 610};
    sheetPanel(p);
    const ALLEGRO_COLOR SUB = rgb(78, 62, 48);

    spaced(fc[FontRole::Tiny], SUB, p.cx(), p.y + 40, ALLEGRO_ALIGN_CENTRE, "計分", 8);
    al_draw_text(fc[FontRole::HeadingBig], sheet.win ? ink() : rgb(150, 60, 48), p.cx(), p.y + 70, ALLEGRO_ALIGN_CENTRE,
                 sheet.headline.c_str());
    al_draw_line(p.cx() - 20, p.y + 124, p.cx() + 20, p.y + 124, accent(), 3);

    float y = p.y + 150;
    for (auto& r : sheet.rows) {
        al_draw_text(fc[r.strong ? FontRole::Heading : FontRole::Body], r.strong ? ink() : SUB, p.x + 40, y + (r.strong ? 6 : 8), 0,
                     r.label.c_str());
        al_draw_text(fc[FontRole::Serif], r.color, p.x + p.w - 40, y, ALLEGRO_ALIGN_RIGHT, r.value.c_str());
        y += 50;
        al_draw_line(p.x + 40, y - 8, p.x + p.w - 40, y - 8, rgba(92, 64, 42, 0.25f), 1);
    }
    if (!sheet.note.empty()) al_draw_text(fc[FontRole::Body], SUB, p.cx(), y, ALLEGRO_ALIGN_CENTRE, sheet.note.c_str());
    for (auto& b : overButtons) b->draw();
}

void TabletopScene::draw() {
    if (phase == Phase::Setup) {
        drawSetup();
        for (auto& o : fx) o->draw();
    } else if (!tiltTable()) {
        // 平放的桌面：直接畫在螢幕上（不經過圖層，字最清楚）
        tipText.clear();
        drawBackground();
        drawPlay();
        drawFlat();
        if (!tipText.empty() && !rules->isOpen()) drawTip(tipText);
        drawBanner();
        if (phase == Phase::Over) {
            drawScoreSheet();
            for (auto& o : fx) o->draw();
        }
    } else {
        // 1. 桌上的東西畫到圖層（用平常的 2D 座標）
        ImageCenter& ic = ImageCenter::get();
        ALLEGRO_BITMAP* layer = ic.find("table:layer");
        if (!layer) {
            int old = al_get_new_bitmap_flags();
            al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
            layer = al_create_bitmap(DataCenter::W, DataCenter::H);
            al_set_new_bitmap_flags(old);
            ic.put("table:layer", layer);
        }
        ALLEGRO_BITMAP* screen = al_get_target_bitmap();
        al_set_target_bitmap(layer);
        al_clear_to_color(al_map_rgba(0, 0, 0, 0));
        tipText.clear();
        {
            MouseOnTable onTable(true, &screenToTable);
            drawPlay();   // 子類別：桌上的東西
        }
        // 2. 回到螢幕：底圖 → 傾斜的桌面圖層 → 平放的東西、說明與橫幅
        al_set_target_bitmap(screen);
        drawBackground();
        drawTiltedLayer();
        drawFlat();
        if (!tipText.empty() && !rules->isOpen()) drawTip(tipText);
        drawBanner();
        if (phase == Phase::Over) {
            drawScoreSheet();
            for (auto& o : fx) o->draw();   // 勝利彩紙飄在計分紙上面
        }
    }
    rules->draw();   // 規則書永遠在最上層
}
