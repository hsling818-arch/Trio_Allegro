#ifndef TABLETOPSCENE_H
#define TABLETOPSCENE_H

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "../core/Draw.h"
#include "../core/Scene.h"
#include "RuleBook.h"
#include "TableArt.h"

// 四款桌遊（Workshop、Turtle、Trader、Auction）共用的父類別
// 共用：開始畫面、規則書、按鈕、步驟播放、橫幅、計分紙、自動展示
// 子類別：提供自己的規則和桌上的東西（覆寫下面的虛擬函式）
class TabletopScene : public Scene {
public:
    // Engine 只會呼叫這幾個（Scene 的虛擬函式）；流程固定在父類別，細節交給子類別
    void update(double dt) override;
    void draw() override;
    void onMouseDown(float x, float y, int button) override;
    void onMouseUp(float x, float y, int button) override;
    void onKey(int keycode) override;

protected:
    // 開始畫面的標題
    struct Title {
        std::string en;        // 字距加寬的英文小標
        std::string zh;        // 大標題
        std::string tagline;   // 一句話介紹
        ALLEGRO_COLOR accent = tableart::indigo();   // 這款遊戲的代表色
    };
    // 開始畫面的一排選項（例如難度）：按鈕寫 names，選到第 i 個就把 *value 設成 i
    struct Option {
        std::string label;
        std::vector<std::string> names;
        std::vector<std::string> descs;   // 可以空著；有的話會顯示在選項下方
        int* value;
    };
    // 計分紙上的內容
    struct ScoreSheet {
        struct Row {
            std::string label, value;
            ALLEGRO_COLOR color;
            bool strong;
        };
        std::string headline;   // 例如「勝利」
        bool win = false;
        std::vector<Row> rows;
        std::string note;       // 最下面一行小字
    };
    enum class Phase { Setup, Play, Over };

    TabletopScene(std::unique_ptr<RuleBook> rules, Title title, std::vector<Option> options);

    // ---- 子類別一定要提供的（純虛擬函式）----
    virtual void newGame() = 0;                          // 開一局新的（建立規則物件、重設畫面狀態）
    virtual void drawLogo(float x, float y, float size) = 0;   // 開始畫面左上角的標誌
    virtual void drawSetupArt() = 0;                     // 開始畫面右半邊的展示品
    virtual void drawPlay() = 0;                         // 桌上的東西（畫在斜放的桌面圖層上，滑鼠已是桌面座標）
    virtual bool gameOver() const = 0;                   // 規則判定：這局結束了嗎
    virtual void fillScoreSheet(ScoreSheet& sheet) = 0;  // 計分紙要寫什麼
    virtual bool myTurn() const = 0;                     // 現在是不是輪到玩家操作
    virtual void autoMove() = 0;                         // 自動展示：代替玩家做一步

    // ---- 子類別需要時才覆寫的（預設什麼都不做）----
    virtual void updateTable(float dt) { (void)dt; }      // 遊戲中與計分時每幀更新（動畫）
    virtual void onPlayMouseDown(float x, float y, int button) { (void)x; (void)y; (void)button; }
    virtual void onPlayMouseUp(float x, float y, int button) { (void)x; (void)y; (void)button; }
    virtual void onPlayKey(int keycode) { (void)keycode; }
    virtual void onGameOver() {}                         // 剛結束時（例如放下手上的東西）
    virtual void drawFlat() {}                           // 平放在畫面上、不跟著桌面傾斜的東西
    virtual bool tiltTable() const { return true; }      // 桌面要不要往後傾斜（字很多的遊戲可以不斜，字比較清楚）
    virtual void drawBackground() = 0;       // 桌面的底圖

    // ---- 子類別可以直接用的工具 ----
    Phase phase = Phase::Setup;
    void startGame();
    void queue(float dur, std::function<void()> fn) { steps.push_back({dur, std::move(fn)}); }
    bool busy() const { return !steps.empty(); }
    void showBanner(const std::string& s, float dur = 1.3f);
    void tooltip(const std::string& s) { tipText = s; }   // 這一幀滑鼠旁的說明（最後平放著畫）
    void drawPlayButtons();                               // 「規則」「回到合集」和子類別加的按鈕
    LineButton* addPlayButton(Rect r, const std::string& label, std::function<void()> onClick, bool small = false);
    static void drawScore(float x, float y, int value, const std::string& label, int align);
    static void screenToTable(float sx, float sy, float& x, float& y);   // 螢幕座標 → 桌面座標

    std::unique_ptr<RuleBook> rules;               // 每款遊戲自己的規則書（RuleBook 的子類別）
    std::vector<std::unique_ptr<Object>> fx;       // Particle / FloatingText（多型）
    tableart::ShadowLayer shadow;

private:
    struct Step {                 // 依序播放的小步驟
        float dur;
        std::function<void()> run;
    };
    std::deque<Step> steps;
    float autoT = 0;              // 自動展示：離上一步多久了
    float stepT = 0;
    bool stepStarted = false;

    std::string banner;
    float bannerT = 0, bannerDur = 0;
    std::string tipText;

    Title title;
    std::vector<Option> options;
    std::vector<std::vector<LineButton*>> optionButtons;
    std::vector<std::unique_ptr<LineButton>> setupButtons, playButtons, overButtons;

    // 斜放的桌面：桌上的東西先照平常的 2D 座標畫到一張圖層，再把圖層當成往後傾斜的 3D 平面畫出來
    static constexpr float TILT_DEG = 15;     // 桌面往後傾斜的角度
    static constexpr float TILT_NEAR = 1000;  // 相機到桌面下緣的距離（越大透視越弱）
    bool tilted() const { return phase != Phase::Setup && tiltTable(); }
    void drawTiltedLayer();
    void finishGame();
    void updateAutoPlay(float dt);

    float optionLabelY(int i) const;
    void drawSetup();
    void drawBanner();
    void drawScoreSheet();
};

#endif
