#ifndef CORE_CONFIG_H
#define CORE_CONFIG_H

// 所有可以調整的遊戲參數。這裡只有宣告，數值寫在 Config.cpp
namespace config {

// 遊戲中可以用按鍵切換
extern float gameSpeed;     // F2 變慢、F3 變快
extern bool invincible;     // F1 無敵模式
extern bool autoPlay;       // F4 自動展示：電腦代替玩家操作
extern bool fastForward;    // F5 快轉到結局
extern float autoDelay;     // 自動展示時，每一步之前停幾秒

// 回憶三重奏（秒）
extern double trioThink;    // 電腦翻牌前想多久
extern double trioAim;      // 電腦標出要翻的牌多久
extern double trioAfter;    // 翻開後停多久
extern double trioResolve;  // 成功或失敗的結果停多久

// 方塊計畫
extern int blockActions;    // 每回合幾次行動
extern int blockLocks[4];   // 四種難度，對手一開始有幾個鎖

// 龜龜賽跑
extern int turtleCoins;     // 起始金幣
extern int turtlePay[5];    // 終局下注：第 1～5 個押對的人各拿多少

// 期貨商人
extern int traderWinPoints; // 幾分獲勝
extern int traderHandLimit; // 手上最多幾個籌碼
extern int traderBuyer;     // 大買家給幾分

// 房產拍賣會
extern int auctionCoinsFew;  // 3～4 人時的起始金幣
extern int auctionCoinsMany; // 5～6 人時的起始金幣

}  // namespace config

#endif