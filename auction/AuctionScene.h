#ifndef AUCTIONSCENE_H
#define AUCTIONSCENE_H

#include <algorithm>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "../common/TabletopScene.h"
#include "AuctionAI.h"
#include "AuctionGame.h"

// 房產拍賣會的畫面與操作。規則在 AuctionGame，這裡只負責畫圖和處理滑鼠
class AuctionScene : public TabletopScene {
public:
    AuctionScene();

protected:
    // ---- 覆寫 TabletopScene 的虛擬函式 ----
    void newGame() override;
    void drawLogo(float x, float y, float size) override;
    void drawSetupArt() override;
    void drawPlay() override;
    bool gameOver() const override { return game && game->over() && !revealing; }
    void fillScoreSheet(ScoreSheet& sheet) override;
    void updateTable(float dt) override;
    void onPlayMouseDown(float x, float y, int button) override;
    void onPlayKey(int keycode) override;
    bool myTurn() const override;
    void autoMove() override;
    bool tiltTable() const override { return false; }
    void drawBackground() override;   // 拍賣廳

private:
    // ---- 選項 ----
    int opponents = 1;            // 0～3 → 2～5 個電腦（3～6 人）
    int difficulty = 1;           // 0 簡單 1 普通 2 困難

    std::unique_ptr<AuctionGame> game;
    std::mt19937 aiRng;
    std::string typed;            // 你用鍵盤打的價錢（還沒喊出去）
    float shakeT = 99;            // 價錢不行時，號碼牌抖一下
    void submitBid();

    // ---- 畫面自己的狀態（規則已經往前走了，畫面還在演動畫）----
    bool selling = false;         // 拍賣台上現在擺的是支票（下半場）
    std::vector<int> row;         // 拍賣台上的卡（-1 = 被拿走了）
    std::vector<float> rowAppear; // 每張剛翻開多久（浮現動畫）
    struct Reveal { int player, deed, cheque, slot; };
    std::vector<Reveal> reveals;  // 賣房翻牌：每張房子擺在它換到的支票下面
    bool revealing = false;
    std::vector<int> hiddenDeeds[AUCTION_MAX];    // 還在飛的房子：目的地先不畫
    std::vector<int> freshDeeds[AUCTION_MAX];     // 這一輪剛拿到的房子：大家都看到了，先翻開；下一輪開始就蓋起來（收進手牌）
    bool isFresh(int p, int d) const { return std::find(freshDeeds[p].begin(), freshDeeds[p].end(), d) != freshDeeds[p].end(); }
    int hiddenCheques[AUCTION_MAX] = {};
    std::vector<float> bubbleT;                   // 那個人剛剛喊價多久了（號碼牌彈一下）
    float paddleT[AUCTION_MAX] = {};              // 號碼牌舉起來的程度 0（放下）～ 1（舉高）
    std::string call;                             // 拍賣官喊的話（「5 萬！還有更高的嗎？」「成交！」）
    float callT = 99;
    float gavelT = 99;                            // 落槌動畫：剛敲下去多久
    void auctioneer(const std::string& s) { call = s; callT = 0; }

    // ---- 飛行中的配件 ----
    struct Fly {
        enum Kind { Deed, DeedBack, Cheque, Coin } kind;
        int value;
        float x0, y0, w0, x1, y1, w1;
        float t;                  // < 0 = 還在等
        std::function<void()> land;
    };
    std::vector<Fly> flies;
    void fly(Fly::Kind k, int value, Rect from, Rect to, float delay, std::function<void()> land = {});

    // ---- 流程 ----
    void startTurn();
    void doBid(const AuctionChoice& c);           // 喊價或不跟（你和電腦都走這裡）
    void doSell(int player, int deed);            // 賣房出牌
    void animateTakes(float& wait);
    void afterRoundEnd(float wait);
    void showRow();                               // 拍賣台換成規則裡的這一輪
    std::string playerName(int p) const;

    // ---- 版面 ----
    Rect seatRect(int p) const;
    void sealPos(int p, float& x, float& y) const;
    Rect miniDeedRect(int p, int i) const;        // 電腦座位上第 i 間房子
    Rect handRect(int i) const;                   // 你手上第 i 間房子
    Rect rowRect(int i) const;                    // 拍賣台上第 i 張
    Rect revealRect(int i) const;                 // 翻牌時，第 i 張支票下面的房子
    Rect chequePile(int p, int i) const;          // 某人拿到的第 i 張支票
    Rect deckRect() const { return {36, 188, 96, 134}; }
    Rect paddleRect() const { return {97, 388, 84, 84}; }   // 我的號碼牌（輪到我時拿在手上）
    int handAt(float x, float y) const;
    int rowAt(float x, float y) const;

    // ---- 繪圖 ----
    void drawSeats();
    void drawRow();
    void drawMine();
    void drawLectern();
    float lecternX() const { return 1186; }
    void drawFlies();
    void drawSeal(float x, float y, float r, int p, bool active);
};

#endif
