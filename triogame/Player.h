#ifndef PLAYER_H
#define PLAYER_H

#include <vector>
#include <string>
#include <map>
#include <random>
#include <algorithm>
#include "Card.h"

struct MemoryKey {
    int type;       // 0: 中央桌上牌, 1: 玩家手牌
    int playerIdx;
    int cardIdx;

    bool operator<(const MemoryKey& other) const {
        if (type != other.type) return type < other.type;
        if (playerIdx != other.playerIdx) return playerIdx < other.playerIdx;
        return cardIdx < other.cardIdx;
    }
};

struct Memory {
    std::map<MemoryKey, int> knownCards;

    void updateMemory(MemoryKey key, int value, int difficulty) {
        // 只要以前記住過，就絕對不會忘記！不重複進行機率判定
        if (knownCards.count(key)) return;

        if (difficulty == 2) {
            knownCards[key] = value;
        } else if (difficulty == 1) {
            // 每個 AI 呼叫此函數時，都會各自經歷獨立的 65% 判定
            static std::mt19937 gen(std::random_device{}());
            std::uniform_int_distribution<> dis(1, 100);
            if (dis(gen) <= 65) {
                knownCards[key] = value;
            }
        }
    }
};

class Player {
public:
    std::string name;
    std::vector<Card> hand;
    std::vector<Card> collected;
    bool isAI;
    int difficulty;
    Memory memory;      // 每個 Player 物件都有獨立的 memory 容器，記憶完全獨立

    // 結算畫面用的戰績統計
    int flipCount = 0;  // 總共翻了幾張牌
    int failCount = 0;  // 失敗的回合數

    Player(std::string n, bool ai = false, int diff = 0)
        : name(n), isAI(ai), difficulty(diff) {}

    void sortHand() {
        std::sort(hand.begin(), hand.end(), [](const Card& a, const Card& b) {
            return a.value < b.value;
        });
    }
};

#endif
