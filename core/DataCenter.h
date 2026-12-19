#ifndef CORE_DATACENTER_H
#define CORE_DATACENTER_H

#include <allegro5/allegro.h>
#include <memory>
#include <string>
#include "Scene.h"

// 全程式共用的資料（Singleton）：滑鼠、時間、要切換到哪個場景
class DataCenter {
public:
    static DataCenter& get() {
        static DataCenter instance;
        return instance;
    }
    DataCenter(const DataCenter&) = delete;
    DataCenter& operator=(const DataCenter&) = delete;

    // ---- 視窗 ----
    static const int W = 1280;
    static const int H = 720;
    ALLEGRO_DISPLAY* display = nullptr;

    // ---- 輸入狀態（由 Engine 每次收到事件時更新）----
    float mouseX = 0, mouseY = 0;

    // ---- 時間 ----
    double clock = 0;   // 程式啟動後經過的秒數

    // ---- 場景切換：先記下來，等這一幀結束才真正切換 ----
    void changeScene(std::unique_ptr<Scene> s) { pendingScene = std::move(s); }
    std::unique_ptr<Scene> pendingScene;
    bool quit = false;

    // ---- 命令列參數（測試 / 展示用）----
    std::string argGame;   // --game trio / workshop / turtle / trader / auction
    int argSeed = 0;       // --seed N：固定亂數，每次開局都一樣

private:
    DataCenter() = default;
};

#endif
