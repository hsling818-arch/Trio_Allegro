#ifndef TRADERRULEBOOK_H
#define TRADERRULEBOOK_H

#include "../common/RuleBook.h"

// 期貨商人的規則書，只放內容，翻頁在父類別 RuleBook
class TraderRuleBook : public RuleBook {
public:
    TraderRuleBook();
};

#endif
