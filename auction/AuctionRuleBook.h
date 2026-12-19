#ifndef AUCTIONRULEBOOK_H
#define AUCTIONRULEBOOK_H

#include "../common/RuleBook.h"

// 房產拍賣會的規則書，只放內容，翻頁在父類別 RuleBook
class AuctionRuleBook : public RuleBook {
public:
    AuctionRuleBook();
};

#endif
