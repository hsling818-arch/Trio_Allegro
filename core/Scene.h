#ifndef CORE_SCENE_H
#define CORE_SCENE_H

#include <memory>

// 所有畫面的父類別。Engine 只認得 Scene，換遊戲就是換一個 Scene（多型）
//   HubScene、TrioScene 直接繼承
//   WorkshopScene、TurtleScene、TraderScene、AuctionScene 透過 TabletopScene 繼承
class Scene {
public:
    virtual ~Scene() = default;

    virtual void update(double dt) = 0;
    virtual void draw() = 0;

    virtual bool isGame() const { return true; }   // 大廳會改成 false（不能按自動展示）

    // 輸入事件（預設忽略，子類別需要時再覆寫）
    virtual void onMouseDown(float x, float y, int button) { (void)x; (void)y; (void)button; }
    virtual void onMouseUp(float x, float y, int button) { (void)x; (void)y; (void)button; }
    virtual void onKey(int keycode) { (void)keycode; }
};

// 場景工廠：讓各遊戲可以「回到合集」而不用互相 #include
std::unique_ptr<Scene> createHubScene();
std::unique_ptr<Scene> createTrioScene();
std::unique_ptr<Scene> createWorkshopScene();
std::unique_ptr<Scene> createTurtleScene();
std::unique_ptr<Scene> createTraderScene();
std::unique_ptr<Scene> createAuctionScene();

#endif
