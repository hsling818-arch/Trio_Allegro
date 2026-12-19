#ifndef BLOCKRULEBOOK_H
#define BLOCKRULEBOOK_H

#include "../common/RuleBook.h"
#include "PuzzleCard.h"

// 方塊計畫的規則書，只放內容，翻頁在父類別 RuleBook
class BlockRuleBook : public RuleBook {
public:
    BlockRuleBook();

private:
    // 圖例用的範例拼圖
    PuzzleCard small1, small1Done, big1, colCards[3];
};

#endif
