#ifndef CORE_IMAGECENTER_H
#define CORE_IMAGECENTER_H

#include <allegro5/allegro.h>
#include <map>
#include <string>

// ImageCenter：圖片資源中心（Singleton）
// - get("assets/xxx.png")：第一次用到才讀檔，之後都用同一張
// - put("名稱", bitmap)：登記程式自己算出來的圖（例如木紋、陰影圖層）
// - find("名稱")：只找已經有的，沒有就回傳 nullptr
class ImageCenter {
public:
    static ImageCenter& get() {
        static ImageCenter instance;
        return instance;
    }
    ALLEGRO_BITMAP* get(const std::string& key);
    void put(const std::string& key, ALLEGRO_BITMAP* bmp);
    ALLEGRO_BITMAP* find(const std::string& key) const;
    void shutdown();

private:
    ImageCenter() = default;
    std::map<std::string, ALLEGRO_BITMAP*> images;
};

#endif
