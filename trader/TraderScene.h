#ifndef TRADERSCENE_H
#define TRADERSCENE_H

#include <algorithm>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "../common/TabletopScene.h"
#include "TraderAI.h"
#include "TraderGame.h"

// 期貨商人的畫面與操作。規則在 TraderGame，這裡只負責畫圖和處理滑鼠
class TraderScene : public TabletopScene {
public:
    TraderScene();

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
    void onGameOver() override { picked.clear(); }
    void drawBackground() override;
    bool myTurn() const override;
    void autoMove() override;
    bool tiltTable() const override { return false; }   // 卡片上數字很多：桌面平放，字才清楚

private:
    // ---- 選項 ----
    int opponents = 1;            // 0/1/2 → 1～3 個電腦
    int difficulty = 1;           // 0 簡單 1 普通 2 困難

    std::unique_ptr<TraderGame> game;
    std::mt19937 aiRng;
    TraderChoice aiChoice;
    std::vector<int> picked;      // 這回合點選的貨（湊滿就自動進貨）

    // ---- 飛行中的配件：飛到了才算「到手」，所以畫面上的數量先扣掉還在飛的 ----
    struct Fly {
        enum Kind { Chip, Face, Back, BuyerTile } kind;
        int chipKind = 0;         // Chip：哪一種籌碼
        ShopCard card;                // Face：哪張卡
        int tier = 0;             // Back：卡背的等級
        Buyer buyer;              // BuyerTile
        float x0, y0, s0, x1, y1, s1;   // 起點、終點；s = 籌碼半徑或卡片寬度
        float t;                  // < 0 = 還在等（錯開出發）
        std::function<void()> land;     // 落地時做的事（把「在飛」的計數扣回來）
    };
    std::vector<Fly> flies;
    int inBank[TOKEN_KINDS] = {};                 // 正在飛回交易所的籌碼
    int inHand[MAX_PLAYERS][TOKEN_KINDS] = {};    // 正在飛到某人手上的籌碼
    int inBonus[MAX_PLAYERS][GOODS] = {};         // 正在飛過去的店
    int inReserved[MAX_PLAYERS] = {};             // 正在飛過去的簽約卡
    std::vector<int> hiddenCards;                 // 還在飛的卡（id）：目的地先不畫
    std::vector<Buyer> shownBuyers;               // 桌上畫出來的大買家（飛走時才拿掉）
    struct Appear { int id; float t; };            // 剛翻開的卡：慢慢浮現
    std::vector<Appear> appear;

    std::vector<Rect> focus;      // 電腦正在看的東西（畫一圈）
    float pulse[MAX_PLAYERS] = {};
    bool finalAnnounced = false;

    // ---- 流程 ----
    void startTurn();
    void doChoice(const TraderChoice& c);   // 玩家和電腦都走這裡：做行動、排動畫、換下一位
    void afterAction();
    std::string playerName(int p) const;
    void flyChip(int kind, float x0, float y0, float r0, float x1, float y1, float r1, float delay, std::function<void()> land);

    // ---- 版面（桌面座標）----
    static constexpr float CW = 100, CH = 140;  // 市場上一張卡
    float rowY(int tier) const { return 12 + (2 - tier) * 152.f; }   // 最貴的一排在最上面
    Rect marketRect(int tier, int slot) const { return {132 + slot * 112.f, rowY(tier), CW, CH}; }
    Rect deckRect(int tier) const { return {20, rowY(tier), CW, CH}; }
    Rect buyerRect(int i) const { return {578, 8 + i * 92.f, 100, 86}; }
    Rect trayRect() const { return {690, 376, 576, 112}; }            // 交易所的絨布托盤
    float bankX(int k) const { return trayRect().x + 44 + k * 80.f; }   // 右邊留位置寫第幾輪
    float bankY() const { return trayRect().y + 62; }
    Rect seatRect(int p) const;
    float seatScale(int p) const { return std::min(1.2f, seatRect(p).h / 116.f); }   // 座位墊越高，裡面的東西畫越大
    void handChip(int p, int k, float& x, float& y, float& r) const;   // 某人第 k 種籌碼那一疊的位置
    Rect tableauRect(int p, int good, int i) const;                    // 某人第 good 種店的第 i 張
    Rect reservedRect(int p, int i) const;
    void sealPos(int p, float& x, float& y) const;

    bool marketAt(float x, float y, int& tier, int& slot) const;
    int deckAt(float x, float y) const;
    int bankAt(float x, float y) const;
    int reservedAt(float x, float y) const;   // 你簽約的第幾張
    int myChipAt(float x, float y) const;

    bool hidden(int id) const;
    float appearAlpha(int id) const;
    int shownBank(int k) const { return game->bank[k] - inBank[k] - pickedCount(k); }
    int shownTokens(int p, int k) const { return game->p[p].tokens[k] - inHand[p][k]; }
    int pickedCount(int k) const;

    // ---- 繪圖 ----
    void drawMarket();
    void drawBuyers();
    void drawBank();
    void drawSeats();
    void drawMine();
    void drawFlies();
    void drawSeal(float x, float y, float r, int p, bool active);
    void drawTips();
};

#endif
