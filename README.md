# 桌遊合集

C++ / Allegro 5 的單機桌遊合集，共五款，對手是電腦：
回憶三重奏、方塊計畫、龜龜賽跑、期貨商人、房產拍賣會。

## 執行

執行檔要和 assets 資料夾放在一起。

Visual Studio：用 NuGet 安裝 Allegro，開啟 Font、TTF、Primitives、Image、Audio、Audio Codec。
語言標準設 C++17，C/C++ 命令列加上 /utf-8，再把所有資料夾的 .cpp 和 .h 加入專案。

MSYS2（ucrt64）：

    g++ -std=c++17 -O2 main.cpp */*.cpp -o trio.exe $(pkg-config --cflags --libs allegro-5 allegro_font-5 allegro_ttf-5 allegro_primitives-5 allegro_image-5 allegro_audio-5 allegro_acodec-5)

## 按鍵

    滑鼠左鍵   操作
    F1         無敵模式
    F2 / F3    變慢 / 變快
    F4         自動展示，再按一次停止
    F5         快轉到結局
    M          靜音
    F12        截圖

無敵模式的效果：

    回憶三重奏   看得到所有牌，翻錯也不會換人
    方塊計畫     行動次數用不完
    龜龜賽跑     下注不會賠，而且拿更多
    期貨商人     開店不用付貨
    房產拍賣會   買房不用錢

## 調參數

全部在 core/Config.cpp，改完重新編譯。例如 gameSpeed 是速度，traderWinPoints 是期貨商人幾分結束。

也可以用命令列：trio.exe --game turtle --speed 2 --seed 7

## 程式架構

    main.cpp    建立 Engine 並執行
    core/       視窗、事件、字型、圖片、音效、參數
    common/     桌遊共用的畫面和規則書
    hub/        選遊戲的櫃子
    triogame/ workshop/ turtle/ trader/ auction/    五款遊戲

繼承關係：

    Scene                   一個畫面
      HubScene              櫃子
      TrioScene             回憶三重奏
      TabletopScene         共用開始畫面、按鈕、計分紙、自動展示
        WorkshopScene       方塊計畫
        TurtleScene         龜龜賽跑
        TraderScene         期貨商人
        AuctionScene        房產拍賣會

    Object                  畫面上的東西
      Button > LineButton   按鈕
      Particle              粒子
      FloatingText          浮動文字
      GameBox               櫃子上的遊戲盒
      RuleBook              規則書，每款桌遊各繼承一本

Engine 只呼叫 Scene 的 update 和 draw，換遊戲就是換一個 Scene。
四款桌遊都分成三部分：Game 管規則，Scene 管畫面和滑鼠，AI 決定電腦怎麼走（方塊計畫的對手照固定規則，寫在 WorkshopGame）。
玩家的每種行動也是一個類別（例如 TurtleAction 的子類別），Game 先用 canExecute 檢查，再 execute。

## 素材來源

回憶三重奏改編自同名桌遊，其他四款的機制參考現代桌遊，名稱另取。插圖用 AI 生成，音效自製。

音樂：
- "Off to Osaka"、"No Frills Salsa"、"Carpe Diem"，Kevin MacLeod (incompetech.com)，CC BY 4.0
- "Speakeasy"，Shane Ivers (https://www.silvermansound.com)，CC BY 4.0
- "The Entertainer"，Scott Joplin，公有領域，錄音來自 Wikimedia Commons（使用者 IE）

CC BY 4.0 授權：http://creativecommons.org/licenses/by/4.0/

字型：源泉圓體 GenSenRounded 2 TW（ButTaiwan）、Noto Serif TC，SIL OFL 1.1
