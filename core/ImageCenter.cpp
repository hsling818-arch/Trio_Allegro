#include "ImageCenter.h"
#include <cstdio>

ALLEGRO_BITMAP* ImageCenter::get(const std::string& path) {
    if (ALLEGRO_BITMAP* cached = find(path)) return cached;
    int old = al_get_new_bitmap_flags();
    al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR | ALLEGRO_MIPMAP);   // 縮小時也平滑
    ALLEGRO_BITMAP* bmp = al_load_bitmap(path.c_str());
    if (!bmp) {   // 少了檔案：用一小塊桃紅色代替，遊戲不會當掉
        fprintf(stderr, "找不到圖片 %s\n", path.c_str());
        bmp = al_create_bitmap(8, 8);
        ALLEGRO_BITMAP* target = al_get_target_bitmap();
        al_set_target_bitmap(bmp);
        al_clear_to_color(al_map_rgb(255, 0, 255));
        al_set_target_bitmap(target);
    }
    al_set_new_bitmap_flags(old);
    images[path] = bmp;
    return bmp;
}

ALLEGRO_BITMAP* ImageCenter::find(const std::string& key) const {
    auto it = images.find(key);
    return it == images.end() ? nullptr : it->second;
}

void ImageCenter::put(const std::string& key, ALLEGRO_BITMAP* bmp) {
    ALLEGRO_BITMAP* old = find(key);
    if (old && old != bmp) al_destroy_bitmap(old);
    images[key] = bmp;
}

void ImageCenter::shutdown() {
    for (auto& kv : images) al_destroy_bitmap(kv.second);
    images.clear();
}