#ifndef WORKSHOPSCENE_H
#define WORKSHOPSCENE_H

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "../common/TabletopScene.h"
#include "Actions.h"
#include "WorkshopGame.h"

// 方塊計畫的畫面與操作。規則在 WorkshopGame，這裡只負責畫圖和處理滑鼠
class WorkshopScene : public TabletopScene {
public:
    WorkshopScene();

protected:
    // ---- 覆寫 TabletopScene 的虛擬函式 ----
    void newGame() override;
    void drawLogo(float x, float y, float size) override;
    void drawSetupArt() override;
    void drawPlay() override;
    void drawBackground() override;
    bool gameOver() const override;
    void fillScoreSheet(ScoreSheet& sheet) override;
    void updateTable(float dt) override;
    void onPlayMouseDown(float x, float y, int button) override;
    void onPlayMouseUp(float x, float y, int button) override;
    void onPlayKey(int keycode) override;
    bool myTurn() const override { return canHandlePieces(); }
    void autoMove() override;
    void onGameOver() override { cancelAll(); }

private:
    struct Flyer {                // 飛行中的拼圖卡
        PuzzleCard card;
        Rect from, to;
        float t = 0, dur = 0.7f;
        int hideHand = -1;        // 飛到手上時，先把目的地那張藏起來
        int toPile = 0;           // 1 = 飛向我的完成堆，2 = 飛向對手的牌堆（落地前先不顯示）
    };
    int flyingTo(int pile) const;
    struct PieceFlyer {           // 飛行中的拼塊（鎖被移動、拿到新拼塊）
        int type;
        float x0, y0, x1, y1, cell;
        float t = 0, dur = 0.5f, delay = 0;
        bool lock = false;        // 畫成鎖頭，不是拼塊
    };
    struct SupplyItem {           // 桌上我擁有的一個拼塊
        int type;
        float x, y, cell;
        Rect hit;
    };

    // ---- 狀態 ----
    int difficulty = 0;           // 0 入門 1 標準(6) 2 挑戰(3) 3 無敵(0)
    std::unique_ptr<WorkshopGame> game;

    bool holding = false;         // 手上正拿著一個拼塊
    int heldType = -1;
    Shape heldShape;
    bool dragging = false;
    float downX = 0, downY = 0;

    bool masterMode = false;
    std::vector<PlaceAction> tentative;   // 大師行動中暫放的拼塊

    OppPlan plan;
    int highlightSlot = -1;

    float shake = 0;
    float slotAppear[9];
    float lockPulse[3] = {};
    float oppPulse = 0;
    float typeGlow[PIECE_COUNT] = {};
    std::vector<Flyer> flyers;
    std::vector<PieceFlyer> pieceFlyers;
    LineButton* btnEnd = nullptr;

    // ---- 流程 ----
    void startOppTurn();
    void endRound();              // 玩家結束回合 = 一輪結束
    bool playerCanAct() const;
    bool canHandlePieces() const;        // 現在能不能拿起拼塊（玩家回合或最後修飾）
    void afterAction();
    void cancelAll();

    // ---- 操作 ----
    void pickType(int t);
    void tryPlace();
    void placeHeld(int hi, int ox, int oy);
    void doTakeBasic();
    void doUpgrade(int to);
    void doMaster();
    void doEnd();
    void takePuzzle(int slot);

    // ---- 版面 ----
    Rect matRect() const { return {14, 14, 412, 694}; }
    Rect marketRect(int slot) const { return {36 + (slot % 3) * 128.f, 166 + (slot / 3) * 142.f, 112, 134}; }
    Rect handRect(int i) const { return {446 + i * 202.f, 26, 188, 226}; }
    Rect deckRect() const { return {40, 600, 76, 92}; }
    Rect oppPileRect() const { return {268, 28, 72, 86}; }
    Rect myPileRect() const { return {852, 490, 108, 130}; }
    Rect aidRect() const { return {446, 474, 372, 230}; }
    Rect aidItemRect(int type) const;
    float coinX() const { return 1192; }
    float coinY() const { return 510; }
    float cardCell(const Rect& r) const { return r.w * 0.17f; }
    void lockPos(int col, int i, float& x, float& y) const;      // 欄位上方第 i 個鎖的位置
    void oppLockPos(int i, float& x, float& y) const;            // 對手待命的第 i 個鎖
    bool marketDrawRect(int slot, Rect& out, float& alpha) const;
    bool supplyPosOf(int type, float& x, float& y) const;        // 我擁有的某種拼塊最後一個的位置
    void puzzleOrigin(const PuzzleCard& c, const Rect& r, float& px, float& py) const;
    int handAt(float x, float y) const;
    int marketAt(float x, float y) const;
    int aidAt(float x, float y) const;
    bool coinAt(float x, float y) const;
    int supplyAt(float x, float y) const;
    bool snapTarget(int& handIndex, int& ox, int& oy, bool& ok) const;
    std::vector<PuzzleCard> viewHand() const;   // 手牌 + 大師行動暫放的拼塊
    int viewSupply(int t) const;
    std::vector<SupplyItem> supplyLayout() const;
    bool upgradeTarget(int t) const;            // 拿著的拼塊能不能換成 t

    // ---- 繪圖 ----
    void drawShadows();
    void drawOpponent();
    void drawLocks();
    void drawMarket();
    void drawDeck();
    void drawHand();
    void drawSupply();
    void drawAid();
    void drawPile();
    void drawTokens();
    void drawHeld();
    void drawFlyers();
    void drawCard(const PuzzleCard& c, const Rect& r, const PuzzleCard* base = nullptr, float alpha = 1.f);   // 轉給 puzzleart
};

#endif
