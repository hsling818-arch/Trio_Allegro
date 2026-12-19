#ifndef ACTIONS_H
#define ACTIONS_H

#include <string>
#include <vector>
#include "WorkshopGame.h"

// Action：玩家的一個行動（多型）
// WorkshopGame::perform(a) 只呼叫 canExecute / execute / costsAction，
// 不需要知道實際是哪一種行動。要加新行動只要再繼承一個類別。
class Action {
public:
    virtual ~Action() = default;
    virtual bool canExecute(const WorkshopGame& g) const = 0;
    virtual void execute(WorkshopGame& g) = 0;
    virtual bool costsAction() const { return true; }   // 會不會用掉 3 次行動中的一次
};

// 1. 從 3x3 拿一張拼圖到手上
class TakePuzzleAction : public Action {
public:
    explicit TakePuzzleAction(int slot) : slot(slot) {}
    bool canExecute(const WorkshopGame& g) const override;
    void execute(WorkshopGame& g) override;
    int slot;
};

// 2. 從庫存拿一個 1 級拼塊
class TakeBasicPieceAction : public Action {
public:
    bool canExecute(const WorkshopGame& g) const override;
    void execute(WorkshopGame& g) override;
};

// 3. 升級：還一個拼塊，換一個最多高一級的拼塊
class UpgradeAction : public Action {
public:
    UpgradeAction(int from, int to) : from(from), to(to) {}
    bool canExecute(const WorkshopGame& g) const override;
    void execute(WorkshopGame& g) override;
    static bool legal(int from, int to) { return from != to && pieceLevel(to) <= pieceLevel(from) + 1; }
    int from, to;
};

// 4. 放一個拼塊到手上的拼圖
class PlaceAction : public Action {
public:
    PlaceAction(int handIndex, int type, Shape shape, int ox, int oy)
        : handIndex(handIndex), type(type), shape(std::move(shape)), ox(ox), oy(oy) {}
    bool canExecute(const WorkshopGame& g) const override;
    void execute(WorkshopGame& g) override;
    int handIndex, type;
    Shape shape;
    int ox, oy;

protected:
    void placeOnly(WorkshopGame& g);   // 只放，不檢查完成（給子類別重用）
};

// 5. 最後修飾：放拼塊不花行動，但每片扣 1 分，完成的拼圖不給獎勵
class FinishingPlaceAction : public PlaceAction {
public:
    using PlaceAction::PlaceAction;
    bool canExecute(const WorkshopGame& g) const override;
    void execute(WorkshopGame& g) override;
    bool costsAction() const override { return false; }
};

// 6. 大師行動：每張手上的拼圖各放一片，全部算一個行動（每回合一次）
//    由多個 PlaceAction 組成（組合模式）
class MasterAction : public Action {
public:
    void add(const PlaceAction& p) { parts.push_back(p); }
    bool canExecute(const WorkshopGame& g) const override;
    void execute(WorkshopGame& g) override;
    std::vector<PlaceAction> parts;
};

#endif
