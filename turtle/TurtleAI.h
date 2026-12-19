#ifndef TURTLEAI_H
#define TURTLEAI_H

#include <memory>
#include <random>
#include <string>
#include "TurtleGame.h"

// 電腦玩家：先算機率，再替每個能做的行動算「期望值」，選最高的
//
//   單段下注   面額 × P(這段第一) + 1 × P(第二) − 1 × P(其他)
//   擲骰       穩拿 1 元
//   觀眾板     預估會有幾次烏龜停上去（每次 1 元）＋ 對自己手上下注牌的影響
//   終局下注   P(猜中) × 預估名次的獎金 − P(猜錯) × 1
//
// 難度只改「多理性」：在期望值上加多少隨機雜訊、考慮哪些行動
struct TurtleChoice {
    enum Kind { Leg, Roll, Tile, Race } kind = Roll;
    int color = -1;
    int space = -1, face = 1;
    bool winner = true;
    double ev = 0;            // 算出來的期望值（給畫面顯示「電腦在想什麼」）
    std::string reason;       // 一句話說明

    std::unique_ptr<TurtleAction> makeAction() const;
};

// difficulty：0 簡單、1 普通、2 困難
TurtleChoice planTurtleAI(const TurtleGame& g, int difficulty, std::mt19937& rng);

#endif
