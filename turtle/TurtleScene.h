#ifndef TURTLESCENE_H
#define TURTLESCENE_H

#include <memory>
#include <random>
#include <string>
#include <vector>
#include "../common/TabletopScene.h"
#include "TurtleAI.h"
#include "TurtleGame.h"

// 龜龜賽跑的畫面與操作。規則在 TurtleGame，這裡只負責畫圖和處理滑鼠
class TurtleScene : public TabletopScene {
public:
    TurtleScene();

protected:
    // ---- 覆寫 TabletopScene 的虛擬函式 ----
    void newGame() override;
    void drawLogo(float x, float y, float size) override;
    void drawSetupArt() override;
    void drawPlay() override;
    bool gameOver() const override { return game && game->over; }
    void fillScoreSheet(ScoreSheet& sheet) override;
    void updateTable(float dt) override;
    void onPlayMouseDown(float x, float y, int button) override;
    void onPlayKey(int keycode) override;
    bool myTurn() const override;
    void autoMove() override;
    void onGameOver() override { cancelHeld(); }
    void drawFlat() override;     // 最後一顆骰子：畫面四周暗下來
    void drawBackground() override;

private:
    // ---- 選項 ----
    int opponents = 1;            // 0/1/2 → 1～3 個電腦
    int difficulty = 1;           // 0 簡單 1 普通 2 困難
    bool showOdds = false;        // 勝率面板
    LineButton* oddsBtn = nullptr;

    std::unique_ptr<TurtleGame> game;
    std::mt19937 aiRng;
    TurtleGame::Odds odds;        // 目前局面的機率（狀態改變時重算）
    bool oddsDirty = true;
    bool oddsReady = false;       // 算過至少一次（動畫中先顯示上一次的結果，不會閃）

    // ---- 手上拿著的東西（玩家回合）----
    int heldCard = -1;            // 選中的終局下注卡（顏色）
    bool holdingTile = false;     // 拿著觀眾板
    int tileFace = 1;

    // ---- 動畫 ----
    TurtleBoard shown;            // 畫面上的跑道（動畫播完才和規則同步）
    struct Hop {                  // 一群烏龜一格一格跳過去
        std::vector<int> group;   // 由下往上
        int from = 0;             // 出發的格子
        std::vector<int> path;    // 經過的格子（最後一格是終點）
        float t = 0, perHop = 0.26f;
        bool active = false;
        int trapIdx = -1;         // 第幾跳會踩到荷葉／爛泥（-1 = 沒有）
        int trapOwner = -1;
    } hop;
    static constexpr float SHAKE = 0.6f, FLY = 0.6f;   // 搖竹筒、骰子飛出來落地的時間
    struct DieRoll {              // 擲骰的演出：搖竹筒 → 骰子跳出來、在石盤上彈一下 → 停下
        int color = -1, pips = 0;
        float t = 99;             // 從開始擲骰經過的時間
        bool landed = true;
    } dieRoll;
    struct Ripple {               // 水波：烏龜落地、或池面偶爾冒出來的
        float x, y, t, size;
    };
    std::vector<Ripple> ripples;
    float rippleTimer = 0;
    struct CoinFly {              // 金幣一枚一枚飛過去
        float x0, y0, x1, y1, t;  // t < 0 = 還在等
    };
    std::vector<CoinFly> coins;
    float trapFlash[TRACK] = {};  // 荷葉／爛泥被踩到時亮一下
    int leader = -1;              // 目前領先的烏龜（換人時旗子跳過去）
    float leaderPop = 0;
    float tension = 0;            // 最後一顆骰子的緊張感（0 ~ 1，慢慢變化）
    std::vector<std::pair<int, int>> rolledOrder;   // 這一段擲出的骰子 (顏色, 點數)，依序排在骰盤上
    struct TileFly {              // 飛行中的東西：0 = 單段下注牌飛到某人面前，1 / 2 = 終局卡飛到冠軍 / 墊底，
        int kind, color, value, player;   //            3 = 一段結束，荷葉／爛泥飛回主人手上（value = 哪一面）
        float x0, y0, t = 0;
    };
    std::vector<TileFly> tileFlies;
    int aiTarget = -1;            // 電腦正在看的東西（畫面上閃一下）
    TurtleChoice aiChoice;
    float panelPulse[MAX_PLAYERS] = {};

    // ---- 流程 ----
    void startTurn();
    void doChoice(const TurtleChoice& c);   // 玩家和電腦都走這裡：做一個行動、排好動畫、再換下一位
    void afterAction();
    void endLeg();
    void cancelHeld();
    void refreshOdds();
    std::string playerName(int p) const;
    std::string playerSeal(int p) const;

    // ---- 版面（桌面座標）----
    static constexpr float T = 100;         // 跑道一格的大小
    static constexpr float X0 = 56, Y0 = 134;
    void spaceCenter(int space, float& x, float& y) const;   // 格子中心（衝過終點的放在終點線外）
    bool faceLeft(int space) const;
    float forwardDir(int space) const;      // 烏龜在這格往哪個方向前進（弧度）：荷葉／爛泥的箭頭跟著轉
    Rect spaceRect(int space) const;
    float shakerX() const { return 206; }
    float shakerY() const { return 404; }
    float trayX() const { return 390; }      // 中間放骰子的石盤
    float trayY() const { return 330; }
    Rect diceSlot(int i) const { return {trayX() - 110 + i * 46.f, trayY() - 20, 34, 34}; }
    float railY() const { return 158; }      // 掛木牌的竹竿
    Rect legRect(int c) const { return {732 + c * 104.f, 182, 84, 108}; }
    Rect matRect(bool winner) const { return {winner ? 726.f : 992.f, 358, 240, 160}; }
    Rect fanRect(bool winner, int i, int n) const;   // 墊子上第 i 張卡（共 n 張，由左往右排開）
    Rect cardRect(int c) const { return {214 + c * 66.f, 572, 54, 72}; }
    float tileHomeX() const { return 600; }
    float tileHomeY() const { return 610; }
    // ---- 電腦玩家的座位（p ≥ 1）：沿著桌子最上緣排開 ----
    Rect panelRect(int p) const;                     // 整塊座位墊
    Rect seatHandRect(int p, int i) const;           // 手上第 i 張終局卡（背面）
    Rect seatLegRect(int p, int i, int n) const;     // 拿到的第 i 張單段下注牌
    void seatTilePos(int p, float& x, float& y) const;   // 荷葉／爛泥還在手上時放的位置
    void tileHome(int p, float& x, float& y) const;      // 誰的荷葉放回哪裡（你 = 右下角）
    bool tileReturning(int p) const;                 // 這個人的荷葉正在飛回來
    void coinPos(int p, float& x, float& y) const;
    int legAt(float x, float y) const;
    int cardAt(float x, float y) const;
    int pileAt(float x, float y) const;     // 1 = 冠軍、0 = 墊底、-1 = 都不是
    int spaceAt(float x, float y) const;
    bool shakerAt(float x, float y) const;
    bool tileHomeAt(float x, float y) const;

    // ---- 繪圖 ----
    void drawBoard();
    void drawRipples();                     // 水波
    void drawBridge();                      // 終點的紅色小木橋
    void drawTurtles();
    void drawLeaderFlag(float x, float y);
    void drawStack(float x, float y, const std::vector<int>& ids, bool left, float lift = 0, float squash = 0);
    void flyCoins(float x0, float y0, int player, int n, float delay = 0);   // n 枚金幣飛到某人面前（n < 0：從他那裡飛走）
    void addRipple(float x, float y, float size = 1) { ripples.push_back({x, y, 0, size}); }
    void drawDice();
    void drawLegStacks();
    void drawPiles();
    void drawPlayers();
    void drawMine();
    void drawOdds();
    void drawFlying();
};

#endif
