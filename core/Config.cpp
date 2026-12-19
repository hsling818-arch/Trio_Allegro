#include "Config.h"

// 要調參數改這個檔案就好，改完重新編譯
namespace config {

// 模式（遊戲中也可以用 F1～F5 切換）
float gameSpeed = 1.0f;     // 整體速度：1 正常、2 兩倍快、0.5 慢一半
bool invincible = false;    // 一開始就無敵
bool autoPlay = false;      // 自動展示
bool fastForward = false;   // 快轉到結局
float autoDelay = 0.8f;     // 自動展示每一步之間停幾秒

// 回憶三重奏（秒）
double trioThink = 0.9;     // 電腦翻牌前想多久
double trioAim = 0.9;       // 電腦選好牌後停多久
double trioAfter = 1.2;     // 翻開後停多久
double trioResolve = 2.8;   // 成功或失敗的畫面停多久

// 方塊計畫
int blockActions = 3;               // 每回合幾次行動
int blockLocks[4] = {6, 6, 3, 0};   // 對手的鎖：入門、標準、挑戰、地獄

// 龜龜賽跑
int turtleCoins = 3;                    // 起始金幣
int turtlePay[5] = {8, 5, 3, 2, 1};     // 終局下注第 1～5 個猜對的獎金

// 期貨商人
int traderWinPoints = 15;   // 幾分結束
int traderHandLimit = 10;   // 手上最多幾個籌碼
int traderBuyer = 3;        // 大買家給幾分

// 房產拍賣會（起始金幣）
int auctionCoinsFew = 18;   // 3～4 人
int auctionCoinsMany = 14;  // 5～6 人

}  // namespace config
