#ifndef CORE_OBJECT_H
#define CORE_OBJECT_H

// 畫面上的東西的父類別（按鈕、粒子、浮動文字…）
// 場景用一個 vector 放 Object 指標，每一幀呼叫 update / draw（多型）
class Object {
public:
    virtual ~Object() = default;

    virtual void update(double dt) { (void)dt; }   // 每幀更新（預設什麼都不做）
    virtual void draw() = 0;                         // 每幀繪製（子類別一定要實作）

    bool isAlive() const { return alive; }
    void kill() { alive = false; }

protected:
    bool alive = true;   // 設成 false 之後，場景會在下一幀把它移除
};

#endif
