#ifndef CORE_FONTCENTER_H
#define CORE_FONTCENTER_H

#include <allegro5/allegro_font.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

// 字型用途（不用記檔名和大小，用「角色」取字型）
// Serif*：卡牌上印刷感的數字（Georgia）；Body：說明文字；Heading*、Display、ButtonSmall：標題和按鈕（都是源泉圓體，一個中黑、一個粗體）
enum class FontRole {
    Title, Big, Mid, Small, Tiny, Huge, Num,
    Serif, SerifSmall, SerifTiny, SerifBig,
    Body, Heading, HeadingBig, Display, ButtonSmall,
    Count
};

// FontCenter：字型資源中心（Singleton）
// 啟動時載入一次，之後 FontCenter::get()[FontRole::Mid] 直接拿來用
class FontCenter {
public:
    static FontCenter& get() {
        static FontCenter instance;
        return instance;
    }
    bool init();
    void shutdown();

    ALLEGRO_FONT* operator[](FontRole r) const { return fonts[(int)r]; }

    // 要把字放大／縮小 scale 倍時用：回傳「剛好那個大小」重新載入的字型（第一次用到才載入，之後共用），
    // leftover 是還差的一點點縮放（接近 1）。
    // 為什麼：TTF 字型載入後每個字是一張固定大小的小圖，直接用座標縮放會把小圖拉大或縮小，字就糊了；
    //        改用正確大小重新產生字的圖，字邊才會銳利。
    ALLEGRO_FONT* atScale(ALLEGRO_FONT* f, float scale, float& leftover);

    // 指定字型檔和字級（例如房產拍賣會的思源宋體）；第一次用到才載入，之後共用；找不到檔案回傳 nullptr
    ALLEGRO_FONT* file(const std::string& path, int size);

private:
    FontCenter() = default;
    ALLEGRO_FONT* load(const std::vector<std::string>& paths, int size, std::string* chosen);
    ALLEGRO_FONT* fonts[(int)FontRole::Count] = {};
    std::string paths[(int)FontRole::Count];   // 每個角色實際載入的字型檔
    int sizes[(int)FontRole::Count] = {};      // 每個角色的字級
    std::map<std::pair<int, int>, ALLEGRO_FONT*> sized;   // (角色, 字級) → 重新載入的字型
    std::map<std::pair<std::string, int>, ALLEGRO_FONT*> files;   // (檔名, 字級) → 字型
};

#endif
