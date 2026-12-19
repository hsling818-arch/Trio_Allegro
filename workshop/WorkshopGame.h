#ifndef WORKSHOPGAME_H
#define WORKSHOPGAME_H

#include <random>
#include <string>
#include <vector>
#include "PuzzleCard.h"

class Action;

// 一張拼圖完成時留下的紀錄（給畫面做特效用）
struct Completion {
    PuzzleCard card;
    int handIndex;
    int rewardType;   // -1 = 沒拿到獎勵（庫存用完或最後修飾階段）
};

// 對手（AI）這一回合的計畫：先算好，畫面再一步一步演出
struct OppPlan {
    int slot = -1;              // 拿哪一格（row*3+col），-1 = 沒得拿
    int col = -1;
    bool release = false;       // true = 三欄都被鎖，這回合只把每欄拿掉一個鎖
};

enum class Stage { PlayerTurn, OppTurn, Finishing, Over };

// WorkshopGame：只管規則和資料，不碰任何繪圖
// （畫面由 WorkshopScene 負責 —— 規則與畫面分離）
class WorkshopGame {
public:
    static const int HAND_MAX = 4;

    explicit WorkshopGame(int oppStartPieces, unsigned seed);

    // ---- 資料 ----
    std::mt19937 rng;
    int reserve[PIECE_COUNT];       // 公共庫存
    int supply[PIECE_COUNT] = {};   // 玩家手上的拼塊
    std::vector<PuzzleCard> deck;   // back() 是牌堆頂
    PuzzleCard grid[9];             // 3x3 公開拼圖，index = row*3+col
    std::vector<PuzzleCard> hand;   // 玩家正在拼的拼圖（最多 4 張）
    std::vector<PuzzleCard> myPile; // 玩家完成的拼圖
    std::vector<PuzzleCard> oppPile;// 對手拿走的拼圖
    int locks[3] = {1, 2, 1};       // 每一欄上方的鎖（1 級拼塊）
    int oppSupply = 0;              // 對手的拼塊（下回合會拿去鎖欄位）

    Stage stage = Stage::OppTurn;   // 每一輪由對手先開始
    int actionsLeft = 0;
    bool masterUsed = false;
    bool endTriggered = false;      // 牌堆已經用完
    bool finalTurn = false;         // 正在進行最後一輪（牌堆用完後的那一輪）
    int finishingPenalty = 0;       // 最後修飾放了幾片（每片扣 1 分）
    int turn = 1;
    bool gentle = false;            // 入門難度（自訂）：對手改拿分數最低的拼圖

    std::vector<Completion> lastCompletions;   // 最近一次行動完成的拼圖

    // ---- 玩家 ----
    bool perform(Action& a);        // 檢查 → 執行 → 扣行動次數（多型呼叫）
    void endPlayerTurn();           // 玩家結束回合 = 這一輪結束
    void finishFinishing();         // 最後修飾結束 → 算分

    // 給 Action 用的規則函式
    bool takePuzzle(int slot);
    void checkCompletions(bool giveRewards);
    int takeFromReserve(int type);  // 庫存沒了就換同級、再換低一級；回傳實際拿到的種類，-1 = 沒有

    // ---- 對手（分成幾步，讓畫面可以慢慢演）----
    OppPlan oppPlan() const;
    void oppTake(const OppPlan& p);
    void oppMoveLocks(const OppPlan& p);
    void oppRefill(const OppPlan& p);
    void oppRelease();              // 三欄全鎖時的回合：每欄拿走一個鎖回庫存
    void oppEndTurn();

    // ---- 計分 ----
    int myScore() const;            // 完成的拼圖分數 - 最後修飾 - 未完成拼圖
    int myPileScore() const;
    int unfinishedPenalty() const;
    int oppScore() const;
    bool playerWins() const { return myScore() > oppScore(); }   // 平手算對手贏

private:
    void refill(int slot);
    int nextId = 0;
};

#endif
