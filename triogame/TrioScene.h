#ifndef TRIOSCENE_H
#define TRIOSCENE_H

#include <allegro5/allegro.h>
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_ttf.h>
#include <allegro5/allegro_primitives.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include "GameManager.h"
#include "CardArt.h"
#include "../core/Scene.h"
#include "../core/Draw.h"
#include "../core/Gfx3D.h"
#include "../core/SoundFX.h"

// Trio 內部的畫面階段（主選單 / 設定 / 規則 / 發牌 / 對戰 / 結算）
enum class TrioPhase { Menu, Setup, About, Dealing, Playing, Ending };

// 每張牌在畫面上的動畫狀態（位置、翻轉角度、傾斜角度會平滑追上目標）
struct CardAnim {
    Vec3 pos;
    float flip = 0;    // 0 = 正面朝上, PI = 背面朝上
    float pitch = 0;   // 0 = 平躺, >0 = 立起來面向鏡頭
    float lift = 0;    // 浮起高度（高亮 / 滑鼠停留）
    bool init = false;
};

// 這一幀要畫的一張牌
struct CardEnt {
    MemoryKey key;
    int value;
    Vec3 pos;
    float flip, pitch, lift, scale;
    bool clickable = false;
    bool isMin = false, isMax = false;
    bool inTurn = false;       // 本回合翻開的牌
    bool aimed = false;        // AI 正要翻的牌
    float depth = 0;
};

struct FlyCard {
    Vec3 from, to;
    int value;
    double start;
    float scale, delay;
};

// TrioScene：回憶三重奏，繼承 Scene
// 字型、音效、滑鼠都從 FontCenter / SoundCenter / DataCenter 取得
class TrioScene : public Scene {
public:
    TrioScene();
    ~TrioScene() override;

    void update(double dt) override;
    void draw() override;
    void onMouseDown(float x, float y, int button) override;
    void onKey(int keycode) override;

private:
    // ---- 資源（字型指標來自 FontCenter，音效來自 SoundCenter）----
    ALLEGRO_FONT *fontTitle, *fontBig, *fontMid, *fontSmall, *fontTiny;
    ALLEGRO_FONT* fontHuge;   // TRIO! 標題
    CardArt art;
    SoundFX& sfx;
    Camera cam;

    // ---- 遊戲狀態 ----
    GameManager game;
    TrioPhase phase;
    float mouseX, mouseY;
    double clock, sceneTime;

    int setupAIs, setupDiff, setupSpeed;   // setupSpeed: 0 慢 / 1 標準 / 2 快

    // ---- 對戰流程 ----
    std::map<MemoryKey, CardAnim> anims;
    bool hoverValid;
    MemoryKey hoverKey;
    int lastTurnMarker;
    size_t lastFlipCount;
    double introTimer;
    int aiPhase;                 // 0 思考, 1 瞄準
    double aiTimer;
    bool aiHasTarget;
    MemoryKey aiTarget;
    bool wasResolving;
    double resolveTimer, resolveElapsed;
    bool lastResolveSuccess;
    int lastResolveValue;
    double shakeTimer;
    bool showChain;
    std::string toast;
    double toastTime;
    int winner;
    std::vector<std::unique_ptr<Object>> fx;   // 彩紙、星光：共用的 Particle（Object 子類別）
    std::vector<FlyCard> flyers;
    int hideTrioPlayer;          // 收牌動畫進行中：先不顯示該玩家最新的 Trio
    double winFxTimer;
    bool labelHover = false, labelAim = false;
    CardEnt labelHoverEnt, labelAimEnt;

    // ---- 流程 ----
    void updatePlaying(double dt);
    void updateEffects(double dt);
    void onClick(float x, float y);
    void startNewGame();
    void enterPlaying();
    void finishResolve();
    void checkGameEnd();
    void checkWinner();
    void showToast(const std::string& s);
    bool canHumanAct() const;
    double dealDuration() const;
    double pace(double base) const;

    // ---- 3D 版面 ----
    int humanIndex() const;
    std::vector<int> aiIndices() const;
    float aiCardScale() const;
    Vec3 seatAnchor(int pIdx) const;
    Vec3 tableSlot(int idx) const;
    void cardTarget(const MemoryKey& k, bool faceUp, Vec3& pos, float& flip, float& pitch, float& scale) const;
    std::vector<CardEnt> buildEntities() const;
    void cardFrame(const CardEnt& e, Vec3& U, Vec3& V, Vec3& N) const;
    Vec3 cardCenter(const CardEnt& e) const;
    bool projectCard(const CardEnt& e, float sx[4], float sy[4], float grow = 1.f) const;
    bool hitCard(const CardEnt& e, float px, float py) const;
    bool cardTopScreen(const CardEnt& e, float& x, float& y) const;

    // ---- 版面（2D）----
    Rect menuButton(int i) const { return {640 - 160.f, 372.f + i * 68, 320, 54}; }
    Rect setupAIButton(int i) const { return {640 - 233.f + i * 118, 206, 106, 50}; }
    Rect setupDiffButton(int i) const { return {640 - 290.f + i * 300, 338, 280, 50}; }
    Rect setupSpeedButton(int i) const { return {640 - 262.f + i * 178, 470, 168, 48}; }
    Rect setupStart() const { return {490, 566, 300, 54}; }
    Rect setupBack() const { return {490, 630, 300, 44}; }
    Rect topButton(int i) const { return {1280 - 16 - 4 * 74 - 3 * 8 + i * 82.f, 12, 74, 40}; }
    Rect endRestart() const { return {640 - 230.f, 560, 210, 52}; }
    Rect endMenu() const { return {640 + 20.f, 560, 210, 52}; }

    // ---- 繪圖 ----
    void drawButton(const Rect& r, const std::string& label, bool selected = false, bool enabled = true);
    void drawPanel(const Rect& r, float alpha = 0.82f);
    void drawMiniCard(float x, float y, float w, int value, float alpha = 1.f);

    void drawBackdrop();
    void drawTable(bool withSlots);
    void drawWorldQuad(ALLEGRO_BITMAP* tex, const Vec3& c, float hw, float hh, ALLEGRO_COLOR col, bool glow);
    void drawCardShadow(const CardEnt& e);
    void drawCardGlow(const CardEnt& e, ALLEGRO_COLOR c, float grow);
    void drawCardMesh(const CardEnt& e, float alpha = 1.f);
    void drawCardsAndEffects();
    void drawCardLabels();
    void drawNameplates();
    void drawNameplate(int pIdx, float x, float y, bool center);
    void drawHUD();
    void drawTray();
    void drawTurnIntro();
    void drawParticles();

    void drawMenu();
    void drawSetup();
    void drawAbout();
    void drawDealing();
    void drawPlaying();
    void drawChainOverlay();
    void drawEnding();
};

#endif
