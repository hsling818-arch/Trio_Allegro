#ifndef TURTLEGAME_H
#define TURTLEGAME_H

#include <array>
#include <random>
#include <string>
#include <vector>

// 龜龜賽跑：規則（完全不碰 Allegro，和 WorkshopGame 一樣「規則與畫面分開」）
//
// 5 隻烏龜在 16 格的跑道上比賽，玩家不控制烏龜，而是「下注」。
// 烏龜走到有別的烏龜的格子會「疊上去」；下面的烏龜移動時，會把背上的全部載走。
// 每一回合輪到的玩家做一件事：
//    1. 單段下注：拿一張某顏色的下注牌（5 → 3 → 2，越早拿越值錢）
//    2. 擲骰：從骰筒放出一顆還沒擲過的骰子，那隻烏龜前進 1～3 格，自己拿 1 元
//    3. 觀眾板：在空格放 +1 或 -1 的觀眾板，烏龜停上去就再前進／後退一格，你拿 1 元
//    4. 終局下注：猜最後的冠軍或墊底，越早猜對獎金越高
// 5 顆骰子都擲完 = 一段結束 → 結算單段下注。任何烏龜衝過終點，遊戲結束。

const int TURTLES = 5;
const int TRACK = 16;            // 格子 0～15，衝過 15 就是終點
const int MAX_PLAYERS = 4;
inline const char* turtleName(int c) {
    static const char* n[TURTLES] = {"紅龜", "黃龜", "綠龜", "藍龜", "紫龜"};
    return n[c];
}

// ---- 跑道：每一格是一疊烏龜（由下往上）----
struct TurtleBoard {
    static const int CELLS = TRACK + 4;   // 多留幾格給衝過終點的烏龜
    signed char cell[CELLS][TURTLES];
    signed char count[CELLS];
    signed char tile[TRACK];               // 觀眾板：0 = 沒有，+1 / -1
    signed char tileOwner[TRACK];

    TurtleBoard();
    void put(int c, int space);            // 開局：把烏龜疊到某格最上面
    void where(int c, int& space, int& height) const;

    struct MoveResult {
        int from = 0, landed = 0, to = 0;  // landed = 擲骰後落下的格子；to = 觀眾板生效後的最終格
        int tileOwner = -1;                // 踩到誰的觀眾板（拿 1 元）
        bool under = false;                // -1 觀眾板：退一格並鑽到那一疊的最下面
        bool finished = false;             // 衝過終點
        std::vector<int> group;            // 一起移動的烏龜（由下往上）
    };
    MoveResult move(int c, int steps);     // 移動烏龜 c（連同背上的）
    void ranking(int out[TURTLES]) const;  // out[0] = 第一名
    bool anyFinished() const;
};

// ---- 一場比賽 ----
struct RaceBet {
    int player, color;
};

class TurtleAction;

class TurtleGame {
public:
    TurtleGame(int players, unsigned seed);

    int players;
    int current = 0;                       // 輪到誰（0 = 你）
    int leg = 1;                           // 第幾段
    bool over = false;
    TurtleBoard board;
    std::array<int, MAX_PLAYERS> coins{};
    std::array<int, MAX_PLAYERS> tickets{};          // 這一段擲骰拿到的金字塔票（每張 +1，已經直接加到 coins）
    std::array<int, MAX_PLAYERS> tilePos{};          // 每人的觀眾板在哪格（-1 = 還在手上）
    std::vector<int> legStack[TURTLES];              // 每色剩下的單段下注牌（最上面在 back）
    std::vector<std::pair<int, int>> legBets[MAX_PLAYERS];   // 每人手上的單段下注牌 (顏色, 面額)
    std::array<std::array<bool, TURTLES>, MAX_PLAYERS> raceCardUsed{};   // 每人每色的終局卡只有一張
    std::vector<RaceBet> winnerBets, loserBets;      // 依下注順序
    bool rolled[TURTLES] = {};                       // 這一段哪幾顆骰子已經擲過

    // ---- 行動（給 TurtleAction 用）----
    bool perform(TurtleAction& a);                   // 合法才執行，然後換下一位
    int diceLeft() const;
    TurtleBoard::MoveResult lastMove;                // 最近一次擲骰的結果（畫面要演）
    int lastDie = 0, lastColor = -1;
    std::mt19937 rng;

    // ---- 結算 ----
    struct Payout {
        int player, delta;
        std::string why;
    };
    bool legOver() const { return diceLeft() == 0 || board.anyFinished(); }
    std::vector<Payout> scoreLeg();                  // 單段結算，並重設下一段
    std::vector<Payout> scoreRace();                 // 終局下注結算（遊戲結束時）
    int winnerIndex() const;                         // 錢最多的玩家（同分：先列者）

    // ---- 機率（AI 和勝率面板用）----
    struct Odds {
        double legFirst[TURTLES] = {}, legSecond[TURTLES] = {};
        double raceWin[TURTLES] = {}, raceLose[TURTLES] = {};
    };
    Odds odds(int raceSamples = 3000) const;          // 單段：窮舉全部骰子結果；終局：隨機模擬

    // ---- 合法性 ----
    bool canTakeLeg(int c) const { return !over && !legStack[c].empty(); }
    bool canRoll() const { return !over && diceLeft() > 0; }
    bool canPlaceTile(int player, int space) const;
    bool canRaceBet(int player, int c) const { return !over && !raceCardUsed[player][c]; }

private:
    void legOdds(Odds& o) const;
    void raceOdds(Odds& o, int samples) const;
};

// TurtleAction：玩家的一個行動（多型，和方塊計畫的 Action 同一招）
// TurtleGame::perform(a) 只呼叫 canExecute / execute，不用知道是哪一種行動
class TurtleAction {
public:
    virtual ~TurtleAction() = default;
    virtual bool canExecute(const TurtleGame& g) const = 0;
    virtual void execute(TurtleGame& g) = 0;
};

class LegBetAction : public TurtleAction {   // 1. 單段下注
public:
    explicit LegBetAction(int color) : color(color) {}
    bool canExecute(const TurtleGame& g) const override { return g.canTakeLeg(color); }
    void execute(TurtleGame& g) override;
    int color;
};

class RollAction : public TurtleAction {     // 2. 擲骰
public:
    bool canExecute(const TurtleGame& g) const override { return g.canRoll(); }
    void execute(TurtleGame& g) override;
};

class SpectatorAction : public TurtleAction {   // 3. 放觀眾板（每段一次，放了就不能動）
public:
    SpectatorAction(int space, int face) : space(space), face(face) {}
    bool canExecute(const TurtleGame& g) const override { return g.canPlaceTile(g.current, space) && (face == 1 || face == -1); }
    void execute(TurtleGame& g) override;
    int space, face;
};

class RaceBetAction : public TurtleAction {  // 4. 終局下注（猜冠軍或墊底）
public:
    RaceBetAction(int color, bool winner) : color(color), winner(winner) {}
    bool canExecute(const TurtleGame& g) const override { return g.canRaceBet(g.current, color); }
    void execute(TurtleGame& g) override;
    int color;
    bool winner;
};

#endif
