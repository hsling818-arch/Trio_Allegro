#ifndef CARD_H
#define CARD_H

class Card {
public:
    int value;
    bool isFaceUp;
    bool isRemoved; // 新增：是否已被當作 Trio 成功拿走

    Card() : value(0), isFaceUp(false), isRemoved(false) {}
    Card(int v) : value(v), isFaceUp(false), isRemoved(false) {}

};

#endif