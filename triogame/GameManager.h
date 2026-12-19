#ifndef GAMEMANAGER_H
#define GAMEMANAGER_H

#include <vector>
#include <algorithm>
#include <random>
#include <string>
#include <fstream>
#include <map>
#include <cstdlib>
#include <cmath>
#include "../core/Config.h"
#include "Card.h"
#include "Player.h"

struct FlippedInfo {
    int type;       // 0: 中央牌, 1: 手牌
    int playerIdx;
    int cardIdx;
    int value;
};

// 核心規則與狀態（不含任何畫面程式碼，畫面交給 TrioScene）
class GameManager {
public:
    std::vector<Card> deck;
    std::vector<Player> players;
    std::vector<Card> tableCards;
    int currentPlayerIndex;
    int turnState;                          // 0: 尚未翻牌, 1: 已翻 1 張, 2: 已翻 2 張相同
    std::vector<FlippedInfo> currentTurnFlipped;

    // --- 給 UI 使用的狀態 ---
    bool resolving;                         // 本回合已分出結果，等待 UI 展示後再蓋牌/收牌
    bool pendingSuccess;                    // 結果是否成功湊齊 Trio
    int turnCount;                          // 已結束的回合數

    GameManager()
        : currentPlayerIndex(0), turnState(0), resolving(false), pendingSuccess(false), turnCount(0) {}

    GameManager(int numHumans, int numAIs, int difficulty) : GameManager() {
        for (int i = 1; i <= 12; i++) {
            for (int j = 0; j < 3; j++) deck.push_back(Card(i));
        }
        std::random_device rd;
        std::mt19937 g(rd());
        std::shuffle(deck.begin(), deck.end(), g);

        for (int i = 0; i < numHumans; i++) players.emplace_back(numHumans == 1 ? "玩家" : "玩家" + std::to_string(i + 1), false, 2);   // 玩家也有記憶，自動展示時用
        for (int i = 0; i < numAIs; i++) players.emplace_back("AI " + std::to_string(i + 1), true, difficulty);

        int numPlayers = (int)players.size();
        int h = 0, t = 0;
        if (numPlayers == 3) { h = 9; t = 9; }
        else if (numPlayers == 4) { h = 7; t = 8; }
        else if (numPlayers == 5) { h = 6; t = 6; }
        else if (numPlayers == 6) { h = 5; t = 6; }

        for (auto& p : players) {
            for (int i = 0; i < h; i++) {
                p.hand.push_back(deck.back());
                deck.pop_back();
            }
            p.sortHand();
        }
        for (int i = 0; i < t; i++) {
            tableCards.push_back(deck.back());
            deck.pop_back();
        }
    }

    static bool isChained(int v1, int v2) {
        if (v1 == 1 && (v2 == 6 || v2 == 8)) return true;
        if (v1 == 2 && (v2 == 5 || v2 == 9)) return true;
        if (v1 == 3 && (v2 == 4 || v2 == 10)) return true;
        if (v1 == 4 && (v2 == 3 || v2 == 11)) return true;
        if (v1 == 5 && (v2 == 2 || v2 == 12)) return true;
        if (v1 == 6 && v2 == 1) return true;
        if (v1 == 8 && v2 == 1) return true;
        if (v1 == 9 && v2 == 2) return true;
        if (v1 == 10 && v2 == 3) return true;
        if (v1 == 11 && v2 == 4) return true;
        if (v1 == 12 && v2 == 5) return true;
        return false;
    }

    int getPlayerCurrentMaxIdx(int pIdx) const {
        const auto& p = players[pIdx];
        for (int i = (int)p.hand.size() - 1; i >= 0; --i) {
            if (!p.hand[i].isFaceUp) return i;
        }
        return -1;
    }

    int getPlayerCurrentMinIdx(int pIdx) const {
        const auto& p = players[pIdx];
        for (int i = 0; i < (int)p.hand.size(); ++i) {
            if (!p.hand[i].isFaceUp) return i;
        }
        return -1;
    }

    // 場上是否還有任何牌（全部被收走則平手）
    bool hasCardsLeft() const {
        for (const auto& c : tableCards) if (!c.isRemoved) return true;
        for (const auto& p : players) if (!p.hand.empty()) return true;
        return false;
    }

    // ================= 翻牌動作 =================
    bool flipTableCard(int idx) {
        if (resolving) return false;
        if (idx < 0 || idx >= (int)tableCards.size() || tableCards[idx].isFaceUp || tableCards[idx].isRemoved) return false;
        tableCards[idx].isFaceUp = true;
        processFlippedCard(tableCards[idx].value, 0, 0, idx);
        return true;
    }

    bool requestShowCard(int pIdx, bool wantMax) {
        if (resolving) return false;
        if (pIdx < 0 || pIdx >= (int)players.size()) return false;
        int idx = wantMax ? getPlayerCurrentMaxIdx(pIdx) : getPlayerCurrentMinIdx(pIdx);
        if (idx == -1) return false;

        players[pIdx].hand[idx].isFaceUp = true;
        processFlippedCard(players[pIdx].hand[idx].value, 1, pIdx, idx);
        return true;
    }

    void processFlippedCard(int value, int type, int pIdx, int cIdx) {
        currentTurnFlipped.push_back({type, pIdx, cIdx, value});
        players[currentPlayerIndex].flipCount++;

        MemoryKey key = {type, pIdx, cIdx};
        for (auto& p : players) {
            p.memory.updateMemory(key, value, p.difficulty);
        }

        if (turnState == 0) {
            turnState = 1;
        } else if (turnState == 1) {
            if (currentTurnFlipped[0].value == value) {
                turnState = 2;
            } else {
                setResolve(false);
            }
        } else if (turnState == 2) {
            if (currentTurnFlipped[0].value == value) {
                setResolve(true);
            } else {
                setResolve(false);
            }
        }
    }

    void setResolve(bool success) {
        resolving = true;
        pendingSuccess = success;
    }

    // UI 展示完結果後呼叫，真正蓋牌 / 收牌並換人
    void finishTurn() {
        if (!resolving) return;
        resolving = false;
        endTurn(pendingSuccess);
    }

    void endTurn(bool success) {
        if (success) {
            int targetVal = currentTurnFlipped[0].value;
            players[currentPlayerIndex].collected.push_back(Card(targetVal));
            std::map<int, std::vector<int>> playerToRemove;

            for (auto& f : currentTurnFlipped) {
                if (f.type == 0) {
                    tableCards[f.cardIdx].isRemoved = true;
                    tableCards[f.cardIdx].isFaceUp = false;
                } else {
                    playerToRemove[f.playerIdx].push_back(f.cardIdx);
                }
            }

            for (auto& pair : playerToRemove) {
                std::sort(pair.second.rbegin(), pair.second.rend());
                for (int idx : pair.second) {
                    players[pair.first].hand.erase(players[pair.first].hand.begin() + idx);
                }
                players[pair.first].sortHand();
            }

            // 手牌被抽走後索引會左移，同步修正每個 AI 的記憶
            for (auto& p : players) {
                std::map<MemoryKey, int> updatedMemory;
                for (auto it = p.memory.knownCards.begin(); it != p.memory.knownCards.end(); ++it) {
                    const MemoryKey& key = it->first;
                    int val = it->second;
                    if (val == targetVal) continue;
                    if (key.type == 0) { updatedMemory[key] = val; continue; }

                    auto found = playerToRemove.find(key.playerIdx);
                    if (found == playerToRemove.end()) { updatedMemory[key] = val; continue; }

                    const std::vector<int>& removedIndices = found->second;
                    if (std::find(removedIndices.begin(), removedIndices.end(), key.cardIdx) != removedIndices.end()) continue;

                    int shiftAmount = 0;
                    for (int remIdx : removedIndices) if (key.cardIdx > remIdx) shiftAmount++;
                    MemoryKey shiftedKey = key;
                    shiftedKey.cardIdx -= shiftAmount;
                    updatedMemory[shiftedKey] = val;
                }
                p.memory.knownCards = updatedMemory;
            }
        } else {
            if (!currentTurnFlipped.empty()) players[currentPlayerIndex].failCount++;
            for (auto& f : currentTurnFlipped) {
                if (f.type == 0) tableCards[f.cardIdx].isFaceUp = false;
                else players[f.playerIdx].hand[f.cardIdx].isFaceUp = false;
            }
        }

        currentTurnFlipped.clear();
        turnState = 0;
        turnCount++;
        bool keepTurn = config::invincible && !players[currentPlayerIndex].isAI;   // 無敵：一直是玩家的回合
        if (!keepTurn) currentPlayerIndex = (currentPlayerIndex + 1) % (int)players.size();
    }

    bool checkWin(int playerIdx) const {
        const auto& p = players[playerIdx];
        for (const auto& c : p.collected) {
            if (c.value == 7) return true;
        }
        for (size_t i = 0; i < p.collected.size(); ++i) {
            for (size_t j = i + 1; j < p.collected.size(); ++j) {
                if (isChained(p.collected[i].value, p.collected[j].value)) return true;
            }
        }
        return false;
    }

    std::string getWinReason(int playerIdx) const {
        const auto& p = players[playerIdx];
        for (const auto& c : p.collected) {
            if (c.value == 7) return "收集到數字 7 的三重奏";
        }
        for (size_t i = 0; i < p.collected.size(); ++i) {
            for (size_t j = i + 1; j < p.collected.size(); ++j) {
                int a = p.collected[i].value, b = p.collected[j].value;
                if (isChained(a, b)) return "連鎖三重奏 [" + std::to_string(a) + "] + [" + std::to_string(b) + "]";
            }
        }
        return "";
    }

    // ================= AI =================
    // 連鎖記憶提取器：預判手牌翻開後的自動遞補，計算當前真正能拿到的完整組合
    std::map<int, std::vector<MemoryKey>> getAIExtractableGroups(int aiIdx) {
        std::map<int, std::vector<MemoryKey>> valueGroups;
        auto& mem = players[aiIdx].memory.knownCards;

        // 1. 中央桌牌分析
        for (int i = 0; i < (int)tableCards.size(); ++i) {
            if (!tableCards[i].isFaceUp && !tableCards[i].isRemoved) {
                MemoryKey key = {0, 0, i};
                if (mem.count(key)) valueGroups[mem[key]].push_back(key);
            }
        }

        // 2. 全場手牌連鎖推導 (包含自己與所有對手)
        for (int pIdx = 0; pIdx < (int)players.size(); ++pIdx) {
            if (players[pIdx].hand.empty()) continue;

            auto valueAt = [&](int i) -> int {
                if (pIdx == aiIdx) return players[pIdx].hand[i].value;   // 自己手牌全知
                MemoryKey k = {1, pIdx, i};
                return mem.count(k) ? mem[k] : -1;
            };

            // --- 最小端(左側)連鎖掃描 ---
            int currentMinIdx = getPlayerCurrentMinIdx(pIdx);
            if (currentMinIdx != -1) {
                int val = valueAt(currentMinIdx);
                if (val != -1) {
                    for (int i = currentMinIdx; i < (int)players[pIdx].hand.size(); ++i) {
                        if (players[pIdx].hand[i].isFaceUp) continue;
                        if (valueAt(i) == val) valueGroups[val].push_back({1, pIdx, i});
                        else break;
                    }
                }
            }

            // --- 最大端(右側)連鎖掃描 ---
            int currentMaxIdx = getPlayerCurrentMaxIdx(pIdx);
            if (currentMaxIdx != -1) {
                int val = valueAt(currentMaxIdx);
                if (val != -1) {
                    for (int i = currentMaxIdx; i >= 0; --i) {
                        if (players[pIdx].hand[i].isFaceUp) continue;
                        if (valueAt(i) != val) break;
                        MemoryKey keyToAdd = {1, pIdx, i};
                        auto& vec = valueGroups[val];
                        bool dup = std::find_if(vec.begin(), vec.end(), [&](const MemoryKey& m) {
                            return m.type == keyToAdd.type && m.playerIdx == keyToAdd.playerIdx && m.cardIdx == keyToAdd.cardIdx;
                        }) != vec.end();
                        if (!dup) vec.push_back(keyToAdd);
                    }
                }
            }
        }
        return valueGroups;
    }

    MemoryKey chooseSmartBlindAction(int aiIdx) {
        struct ActionCandidate { MemoryKey key; bool isKnown; int knownValue; };
        std::vector<ActionCandidate> pool;
        auto& mem = players[aiIdx].memory.knownCards;

        auto addCandidate = [&](MemoryKey k) {
            bool known = mem.count(k) > 0;
            pool.push_back({k, known, known ? mem[k] : -1});
        };

        for (int i = 0; i < (int)tableCards.size(); ++i) {
            if (!tableCards[i].isFaceUp && !tableCards[i].isRemoved) addCandidate({0, 0, i});
        }
        for (int pIdx = 0; pIdx < (int)players.size(); ++pIdx) {
            if (pIdx == aiIdx || players[pIdx].hand.empty()) continue;
            int maxIdx = getPlayerCurrentMaxIdx(pIdx);
            int minIdx = getPlayerCurrentMinIdx(pIdx);
            if (maxIdx != -1) addCandidate({1, pIdx, maxIdx});
            if (minIdx != -1 && minIdx != maxIdx) addCandidate({1, pIdx, minIdx});
        }
        // 保底：場上只剩自己的手牌可以翻
        if (pool.empty()) {
            int maxIdx = getPlayerCurrentMaxIdx(aiIdx);
            int minIdx = getPlayerCurrentMinIdx(aiIdx);
            if (maxIdx != -1) pool.push_back({{1, aiIdx, maxIdx}, true, players[aiIdx].hand[maxIdx].value});
            if (minIdx != -1 && minIdx != maxIdx) pool.push_back({{1, aiIdx, minIdx}, true, players[aiIdx].hand[minIdx].value});
        }
        if (pool.empty()) return {-1, -1, -1};

        std::vector<int> deadValues;
        for (const auto& p : players)
            for (const auto& c : p.collected) deadValues.push_back(c.value);

        std::vector<ActionCandidate> filteredPool;
        for (const auto& cand : pool) {
            if (cand.isKnown) {
                if (std::find(deadValues.begin(), deadValues.end(), cand.knownValue) != deadValues.end()) continue;
                if (turnState > 0 && cand.knownValue != currentTurnFlipped[0].value) continue;
            }
            filteredPool.push_back(cand);
        }
        if (filteredPool.empty()) filteredPool = pool;
        return filteredPool[rand() % filteredPool.size()].key;
    }

    bool executeAIAction(MemoryKey loc) {
        if (loc.type == 0) return flipTableCard(loc.cardIdx);
        if (loc.type == 1) {
            int maxIdx = getPlayerCurrentMaxIdx(loc.playerIdx);
            return requestShowCard(loc.playerIdx, loc.cardIdx == maxIdx);
        }
        return false;
    }

    // 取出該數字目前「合法、可立即點擊」的那張牌
    bool pickClickable(const std::vector<MemoryKey>& keys, MemoryKey& out) const {
        for (const auto& key : keys) {
            if (key.type == 0 ||
                key.cardIdx == getPlayerCurrentMinIdx(key.playerIdx) ||
                key.cardIdx == getPlayerCurrentMaxIdx(key.playerIdx)) {
                out = key;
                return true;
            }
        }
        return false;
    }

    // ----- 理性猜牌：估計「翻某個位置會是數字 v」的機率 -----
    // 數字 v 還有幾張「下落不明」（AI 不知道在哪裡）
    int unlocatedCount(int aiIdx, int v) const {
        for (const auto& p : players)
            for (const auto& c : p.collected)
                if (c.value == v) return 0;                       // 已經被收走了
        const auto& mem = players[aiIdx].memory.knownCards;
        int located = 0;
        for (int i = 0; i < (int)tableCards.size(); ++i) {
            if (tableCards[i].isRemoved) continue;
            auto it = mem.find({0, 0, i});
            if (tableCards[i].isFaceUp ? tableCards[i].value == v : (it != mem.end() && it->second == v)) located++;
        }
        for (int p = 0; p < (int)players.size(); ++p)
            for (int i = 0; i < (int)players[p].hand.size(); ++i) {
                const Card& c = players[p].hand[i];
                if (c.isFaceUp || p == aiIdx) { if (c.value == v) located++; continue; }   // 翻開的、自己的：知道
                auto it = mem.find({1, p, i});
                if (it != mem.end() && it->second == v) located++;
            }
        return std::max(0, 3 - located);
    }

    // 從 AI 的角度，還有幾張牌是完全不知道的
    int unknownCount(int aiIdx) const {
        const auto& mem = players[aiIdx].memory.knownCards;
        int n = 0;
        for (int i = 0; i < (int)tableCards.size(); ++i)
            if (!tableCards[i].isRemoved && !tableCards[i].isFaceUp && !mem.count({0, 0, i})) n++;
        for (int p = 0; p < (int)players.size(); ++p) {
            if (p == aiIdx) continue;
            for (int i = 0; i < (int)players[p].hand.size(); ++i)
                if (!players[p].hand[i].isFaceUp && !mem.count({1, p, i})) n++;
        }
        return std::max(1, n);
    }

    // 找出「最可能翻出 v」的位置。手牌是排好序的，所以：
    //   - 某人最小的牌是 v 的機率 ≈ n 張牌裡最小值剛好是 v（v 越小越可能）
    //   - 最大的牌同理（v 越大越可能）
    //   - 中央的牌：剩下的 v ÷ 所有未知的牌
    // 再用記憶縮小範圍：如果知道那個人某張比較大的牌是 5，他最小的牌一定 ≤ 5
    bool bestGuess(int aiIdx, int v, MemoryKey& out, float& outScore) const {
        const auto& mem = players[aiIdx].memory.knownCards;
        int remaining = unlocatedCount(aiIdx, v);
        if (remaining == 0) return false;
        float pCenter = (float)remaining / unknownCount(aiIdx);
        float best = 0;
        bool found = false;
        auto consider = [&](MemoryKey k, float score) {
            score *= 1.0f + 0.05f * (float)(rand() % 5) / 4.f;   // 同分時稍微隨機，不會每次都一樣
            if (score > best) { best = score; out = k; found = true; }
        };
        for (int i = 0; i < (int)tableCards.size(); ++i)
            if (!tableCards[i].isRemoved && !tableCards[i].isFaceUp && !mem.count({0, 0, i})) consider({0, 0, i}, pCenter);

        for (int p = 0; p < (int)players.size(); ++p) {
            if (p == aiIdx || players[p].hand.empty()) continue;
            int minIdx = getPlayerCurrentMinIdx(p), maxIdx = getPlayerCurrentMaxIdx(p);
            if (minIdx == -1) continue;
            int n = 0, lowKnown = 13, highKnown = 0;   // 蓋著的張數、記得的最小 / 最大值
            for (int i = minIdx; i <= maxIdx; ++i) {
                if (players[p].hand[i].isFaceUp) continue;
                n++;
                auto it = mem.find({1, p, i});
                if (it != mem.end()) { lowKnown = std::min(lowKnown, it->second); highKnown = std::max(highKnown, it->second); }
            }
            auto ordStat = [&](bool wantMin) {   // n 張 1~12 的牌，最小（或最大）剛好是 v 的機率
                double a = wantMin ? (13.0 - v) / 12 : v / 12.0, b = wantMin ? (12.0 - v) / 12 : (v - 1) / 12.0;
                return (float)(std::pow(a, n) - std::pow(b, n));
            };
            float share = remaining / 3.0f;
            if (!mem.count({1, p, minIdx}) && v <= lowKnown) consider({1, p, minIdx}, n <= 1 ? pCenter : ordStat(true) * share);
            if (maxIdx != minIdx && !mem.count({1, p, maxIdx}) && v >= highKnown) consider({1, p, maxIdx}, ordStat(false) * share);
        }
        outScore = best;
        return found;
    }

    // AI 決定「下一張要翻哪張」，但先不翻；UI 會先高亮目標讓玩家看清楚，再呼叫 executeAIAction
    // 理性玩家的順序：「不確定的先翻，確定的留到後面」
    //   例：知道兩張 9 的位置 → 先去猜第三張 9；猜中了才翻那兩張已知的。
    //   猜錯也沒損失：那兩張 9 的位置還是只有自己知道（如果先翻已知的，等於把位置告訴所有人）
    bool planAIStep(MemoryKey& out) {
        int aiIdx = currentPlayerIndex;
        Player& ai = players[aiIdx];
        if (resolving) return false;

        MemoryKey targetAction = {-1, -1, -1};
        bool actionFound = false;
        std::map<int, std::vector<MemoryKey>> valueGroups = getAIExtractableGroups(aiIdx);
        bool smart = ai.difficulty >= 1;   // 簡單難度的 AI 沒有記憶，維持隨機

        if (smart && turnState == 0) {
            // 1. 已經確定湊得齊三張 → 直接拿（7 > 連鎖 > 阻斷 > 其他，沿用下面的優先順序）
            // 2. 否則：挑一個「已知位置最多」的數字，先猜它下落不明的那張
            bool sure = false;
            for (auto& pair : valueGroups) if (pair.second.size() >= 3) sure = true;
            if (!sure) {
                int bestVal = -1;
                float bestScore = 0;
                MemoryKey bestKey{-1, -1, -1};
                for (auto& pair : valueGroups) {
                    int v = pair.first;
                    MemoryKey g;
                    float gs;
                    if (!bestGuess(aiIdx, v, g, gs)) continue;
                    float score = (float)pair.second.size() * 2 + gs * 4;     // 已知越多張越值得
                    if (v == 7) score += 3;                                    // 7 直接獲勝
                    for (auto& c : ai.collected) if (isChained(v, c.value)) score += 2;   // 和自己的收藏連鎖
                    if (score > bestScore) { bestScore = score; bestVal = v; bestKey = g; }
                }
                if (bestVal != -1) { targetAction = bestKey; actionFound = true; }
            }
        }

        if (actionFound) {
            // 上面已經決定好要猜哪一張
        } else if (smart && turnState > 0) {
            int targetVal = currentTurnFlipped[0].value;
            int needed = 3 - turnState;                                       // 還要翻幾張
            auto& known = valueGroups[targetVal];
            MemoryKey g;
            float gs;
            if ((int)known.size() >= needed && pickClickable(known, targetAction)) actionFound = true;   // 已知的夠用 → 收尾
            else if (bestGuess(aiIdx, targetVal, g, gs)) { targetAction = g; actionFound = true; }        // 先猜不確定的
            else if (pickClickable(known, targetAction)) actionFound = true;
        } else if (turnState == 0) {
            int bestVal = -1;
            int bestPriority = 5;     // 數字越小權重越高 (1~4)
            for (auto& pair : valueGroups) {
                if (pair.second.size() < 3) continue;        // 確定能在本輪湊齊 3 張
                int val = pair.first;
                int priority = 4;
                if (val == 7) priority = 1;                    // 1：數字 7 直接獲勝
                else {
                    for (auto& c : ai.collected)               // 2：與自己收藏達成連鎖
                        if (isChained(val, c.value)) { priority = 2; break; }
                }
                if (priority > 2) {                            // 3：阻斷對手連鎖
                    for (int pIdx = 0; pIdx < (int)players.size(); ++pIdx) {
                        if (pIdx == aiIdx) continue;
                        for (auto& c : players[pIdx].collected)
                            if (isChained(val, c.value)) { priority = 3; break; }
                    }
                }
                if (priority < bestPriority) { bestPriority = priority; bestVal = val; }
            }
            if (bestVal != -1 && pickClickable(valueGroups[bestVal], targetAction)) actionFound = true;
        } else {
            int targetVal = currentTurnFlipped[0].value;
            if (valueGroups.count(targetVal) && pickClickable(valueGroups[targetVal], targetAction)) actionFound = true;
        }

        if (!actionFound) targetAction = chooseSmartBlindAction(aiIdx);
        out = targetAction;
        return targetAction.type != -1;
    }

    // 防呆：AI 找不到任何可翻的牌，直接結束回合避免卡死
    void aiGiveUp() {
        if (resolving) return;
        endTurn(false);
    }

    // ================= 存檔 / 讀檔 =================
    bool saveGame(const std::string& filename = "Trio") {
        std::ofstream out(filename);
        if (!out) return false;
        out << currentPlayerIndex << "\n" << 0 << "\n";

        out << tableCards.size() << "\n";
        for (auto& c : tableCards) out << c.value << " " << c.isFaceUp << " " << c.isRemoved << "\n";

        out << players.size() << "\n";
        for (auto& p : players) {
            std::string cleanName = p.name;
            std::replace(cleanName.begin(), cleanName.end(), ' ', '_');
            out << cleanName << " " << p.isAI << " " << p.difficulty << "\n";

            out << p.hand.size() << "\n";
            for (auto& c : p.hand) out << c.value << " " << c.isFaceUp << " " << c.isRemoved << "\n";

            out << p.collected.size() << "\n";
            for (auto& c : p.collected) out << c.value << "\n";

            out << p.memory.knownCards.size() << "\n";
            for (auto& pair : p.memory.knownCards) {
                out << pair.first.type << " " << pair.first.playerIdx << " "
                    << pair.first.cardIdx << " " << pair.second << "\n";
            }
        }
        return (bool)out;
    }

    bool loadGame(const std::string& filename = "Trio") {
        std::ifstream in(filename);
        if (!in) return false;

        // 先讀進暫存，全部成功才覆蓋目前狀態
        int cur = 0, ts = 0;
        std::vector<Card> newTable;
        std::vector<Player> newPlayers;
        in >> cur >> ts;

        size_t tSize = 0; in >> tSize;
        if (!in || tSize > 36) return false;
        for (size_t i = 0; i < tSize; ++i) {
            int val; bool face, removed; in >> val >> face >> removed;
            Card c(val); c.isFaceUp = false; c.isRemoved = removed;
            newTable.push_back(c);
        }

        size_t pSize = 0; in >> pSize;
        if (!in || pSize < 3 || pSize > 6) return false;
        for (size_t i = 0; i < pSize; ++i) {
            std::string name; bool isAI; int diff;
            in >> name >> isAI >> diff;
            std::replace(name.begin(), name.end(), '_', ' ');
            Player p(name, isAI, diff);

            size_t handSize = 0; in >> handSize;
            if (!in || handSize > 36) return false;
            for (size_t j = 0; j < handSize; ++j) {
                int val; bool face, removed; in >> val >> face >> removed;
                Card c(val); c.isFaceUp = false; c.isRemoved = removed;
                p.hand.push_back(c);
            }
            size_t collSize = 0; in >> collSize;
            if (!in || collSize > 12) return false;
            for (size_t j = 0; j < collSize; ++j) {
                int val; in >> val;
                p.collected.push_back(Card(val));
            }
            size_t memSize = 0; in >> memSize;
            if (!in || memSize > 100) return false;
            for (size_t j = 0; j < memSize; ++j) {
                int type, pIdx, cIdx, val;
                in >> type >> pIdx >> cIdx >> val;
                p.memory.knownCards[{type, pIdx, cIdx}] = val;
            }
            newPlayers.push_back(p);
        }
        if (!in || cur < 0 || cur >= (int)pSize) return false;

        tableCards = newTable;
        players = newPlayers;
        deck.clear();
        currentPlayerIndex = cur;
        turnState = 0;
        currentTurnFlipped.clear();
        resolving = false;
        turnCount = 0;
        return true;
    }
};

#endif
