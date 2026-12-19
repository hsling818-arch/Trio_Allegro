#ifndef CORE_ENGINE_H
#define CORE_ENGINE_H

#include <allegro5/allegro.h>
#include <memory>
#include <string>
#include "Scene.h"

// Engine：視窗、事件迴圈、場景切換
// 它只認得 Scene 這個父類別，不知道目前跑的是哪一款遊戲
class Engine {
public:
    ~Engine();
    bool init(int argc, char** argv);
    void run();

private:
    ALLEGRO_EVENT_QUEUE* queue = nullptr;
    ALLEGRO_TIMER* timer = nullptr;
    std::unique_ptr<Scene> scene;
    bool pendingShot = false;
    std::string shotFile;
    int shotCounter = 0;
    double toastTime = 0;
    std::string toast;

    void parseArgs(int argc, char** argv);
    void render();
    void handleKey(int keycode);
    bool handleDemoKey(int keycode);   // F1～F5
    void updateScene(double dt);
    void drawStatus();
    void showToast(const std::string& s);
};

#endif
