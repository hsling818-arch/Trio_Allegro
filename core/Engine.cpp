#include "Engine.h"
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_image.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_ttf.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "Config.h"
#include "DataCenter.h"
#include "Draw.h"
#include "FontCenter.h"
#include "ImageCenter.h"
#include "SoundCenter.h"

// 中文字串必須以 UTF-8 編譯，Allegro 才能正確顯示
static_assert(sizeof("中") == 4,
    "Source must be compiled as UTF-8. Visual Studio: Project Properties > C/C++ > Command Line > add /utf-8");

Engine::~Engine() {
    scene.reset();                       // 先銷毀場景（它可能還拿著貼圖）
    DataCenter::get().pendingScene.reset();
    SoundCenter::get().shutdown();
    ImageCenter::get().shutdown();
    FontCenter::get().shutdown();
    if (timer) al_destroy_timer(timer);
    if (queue) al_destroy_event_queue(queue);
    if (DataCenter::get().display) al_destroy_display(DataCenter::get().display);
}

// 命令列參數：--game turtle（直接進入某款遊戲）、--speed 2、--seed 7（固定亂數）
void Engine::parseArgs(int argc, char** argv) {
    auto& dc = DataCenter::get();
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string name = argv[i];
        std::string value = argv[i + 1];
        if (name == "--game") dc.argGame = value;
        else if (name == "--speed") config::gameSpeed = (float)atof(value.c_str());
        else if (name == "--seed") dc.argSeed = atoi(value.c_str());
    }
}

bool Engine::init(int argc, char** argv) {
    parseArgs(argc, argv);
    if (!al_init()) { fprintf(stderr, "al_init failed\n"); return false; }
    al_init_font_addon();
    al_init_ttf_addon();
    al_init_primitives_addon();
    al_init_image_addon();
    al_install_mouse();
    al_install_keyboard();

    auto& dc = DataCenter::get();
    al_set_new_display_option(ALLEGRO_SAMPLE_BUFFERS, 1, ALLEGRO_SUGGEST);
    al_set_new_display_option(ALLEGRO_SAMPLES, 8, ALLEGRO_SUGGEST);
    dc.display = al_create_display(DataCenter::W, DataCenter::H);
    if (!dc.display) { fprintf(stderr, "al_create_display failed\n"); return false; }
    al_set_window_title(dc.display, "桌遊合集 Board Game Collection");

    FontCenter::get().init();
    if (!SoundCenter::get().init()) fprintf(stderr, "音效初始化失敗，改為靜音模式\n");

    timer = al_create_timer(1.0 / 60.0);
    queue = al_create_event_queue();
    al_register_event_source(queue, al_get_display_event_source(dc.display));
    al_register_event_source(queue, al_get_timer_event_source(timer));
    al_register_event_source(queue, al_get_mouse_event_source());
    al_register_event_source(queue, al_get_keyboard_event_source());

    if (dc.argGame == "trio") scene = createTrioScene();
    else if (dc.argGame == "workshop") scene = createWorkshopScene();
    else if (dc.argGame == "turtle") scene = createTurtleScene();
    else if (dc.argGame == "trader") scene = createTraderScene();
    else if (dc.argGame == "auction") scene = createAuctionScene();
    else scene = createHubScene();

    al_start_timer(timer);
    return true;
}

void Engine::handleKey(int keycode) {
    if (keycode == ALLEGRO_KEY_F12) {   // 全域：截圖
        pendingShot = true;
        shotFile = "screenshot_" + std::to_string(++shotCounter) + ".png";
        return;
    }
    if (keycode == ALLEGRO_KEY_M) {      // 全域：靜音
        SoundCenter::get().toggleMute();
        return;
    }
    if (handleDemoKey(keycode)) return;
    if (scene) scene->onKey(keycode);
}

void Engine::showToast(const std::string& s) {
    toast = s;
    toastTime = 2.0;
}

// F1～F5：展示和調參數用的按鍵，每款遊戲都能用
bool Engine::handleDemoKey(int keycode) {
    switch (keycode) {
    case ALLEGRO_KEY_F1:
        config::invincible = !config::invincible;
        showToast(config::invincible ? "無敵模式：開" : "無敵模式：關");
        return true;
    case ALLEGRO_KEY_F2:
        config::gameSpeed = std::max(0.25f, config::gameSpeed / 2);
        showToast("速度變慢");
        return true;
    case ALLEGRO_KEY_F3:
        config::gameSpeed = std::min(8.0f, config::gameSpeed * 2);
        showToast("速度變快");
        return true;
    case ALLEGRO_KEY_F4:
    case ALLEGRO_KEY_F5:
        if (!scene->isGame()) {
            showToast("先選一款遊戲");
            return true;
        }
        config::autoPlay = !config::autoPlay;
        config::fastForward = config::autoPlay && keycode == ALLEGRO_KEY_F5;
        showToast(config::autoPlay ? "自動展示：開" : "自動展示：關");
        return true;
    }
    return false;
}

// 更新目前的場景。速度 3 倍 = 這一幀更新 3 次
void Engine::updateScene(double dt) {
    float speed = config::fastForward ? 20.0f : config::gameSpeed;
    int times = std::max(1, (int)speed);
    for (int i = 0; i < times; ++i) {
        scene->update(dt * speed / times);
        if (DataCenter::get().pendingScene) {   // 更新完才切換場景
            scene = std::move(DataCenter::get().pendingScene);
            config::autoPlay = config::fastForward = false;
            break;
        }
    }
}

// 左下角顯示目前開了哪些模式
void Engine::drawStatus() {
    std::string s;
    if (config::invincible) s += "無敵　";
    if (config::autoPlay) s += "自動展示　";
    if (config::gameSpeed != 1.0f) {
        char text[32];
        snprintf(text, sizeof(text), "速度 x%g", config::gameSpeed);
        s += text;
    }
    if (s.empty()) return;
    ALLEGRO_FONT* f = FontCenter::get()[FontRole::Tiny];
    float w = (float)al_get_text_width(f, s.c_str()) + 20;
    float y = DataCenter::H - 26.0f;
    al_draw_filled_rectangle(0, y, w, DataCenter::H, gfx::rgba(20, 10, 30, 0.8f));
    al_draw_text(f, gfx::rgb(255, 240, 190), 10, y + 4, 0, s.c_str());
}

void Engine::run() {
    auto& dc = DataCenter::get();
    bool redraw = true;
    while (!dc.quit) {
        ALLEGRO_EVENT ev;
        al_wait_for_event(queue, &ev);
        switch (ev.type) {
        case ALLEGRO_EVENT_DISPLAY_CLOSE: dc.quit = true; break;
        case ALLEGRO_EVENT_TIMER: {
            const double dt = 1.0 / 60.0;
            dc.clock += dt;
            if (toastTime > 0) toastTime -= dt;
            SoundCenter::get().update((float)dt);   // 背景音樂的淡入淡出
            updateScene(dt);
            redraw = true;
            break;
        }
        case ALLEGRO_EVENT_MOUSE_AXES:
            dc.mouseX = (float)ev.mouse.x;
            dc.mouseY = (float)ev.mouse.y;
            break;
        case ALLEGRO_EVENT_MOUSE_BUTTON_DOWN:
            if (scene) scene->onMouseDown((float)ev.mouse.x, (float)ev.mouse.y, ev.mouse.button);
            break;
        case ALLEGRO_EVENT_MOUSE_BUTTON_UP:
            if (scene) scene->onMouseUp((float)ev.mouse.x, (float)ev.mouse.y, ev.mouse.button);
            break;
        case ALLEGRO_EVENT_KEY_DOWN:
            handleKey(ev.keyboard.keycode);
            break;
        default: break;
        }
        if (redraw && al_is_event_queue_empty(queue)) {
            redraw = false;
            render();
        }
    }
}

void Engine::render() {
    auto& dc = DataCenter::get();
    auto drawAll = [&]() {
        if (scene) scene->draw();
        drawStatus();
        if (toastTime > 0) {
            ALLEGRO_FONT* f = FontCenter::get()[FontRole::Mid];
            float a = gfx::clampf((float)toastTime / 0.4f, 0, 1);
            float tw = (float)al_get_text_width(f, toast.c_str()) + 44;
            Rect r = {DataCenter::W / 2.f - tw / 2, 646, tw, 44};
            al_draw_filled_rounded_rectangle(r.x, r.y, r.x + r.w, r.y + r.h, 22, 22, gfx::rgba(20, 10, 30, 0.9f * a));
            gfx::textCentered(f, gfx::rgba(255, 240, 190, a), r, toast);
        }
    };
    if (!pendingShot) {
        drawAll();
        al_flip_display();
        return;
    }
    // 截圖：把這一幀畫到離屏圖上存檔，再貼回畫面
    pendingShot = false;
    int oldFlags = al_get_new_bitmap_flags();
    al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);
    ALLEGRO_BITMAP* shot = al_create_bitmap(DataCenter::W, DataCenter::H);
    al_set_new_bitmap_flags(oldFlags);
    bool ok = false;
    if (shot) {
        al_set_target_bitmap(shot);
        drawAll();
        al_set_separate_blender(ALLEGRO_ADD, ALLEGRO_ZERO, ALLEGRO_ONE, ALLEGRO_ADD, ALLEGRO_ONE, ALLEGRO_ZERO);
        al_draw_filled_rectangle(0, 0, DataCenter::W, DataCenter::H, al_map_rgba_f(0, 0, 0, 1));   // alpha 補成 1
        gfx::normal();
        ok = al_save_bitmap(shotFile.c_str(), shot);
        al_set_target_backbuffer(dc.display);
        al_draw_bitmap(shot, 0, 0, 0);
        al_destroy_bitmap(shot);
    }
    showToast(ok ? "已截圖：" + shotFile : "截圖失敗");
    al_flip_display();
}
