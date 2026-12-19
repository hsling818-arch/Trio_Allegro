#include "FontCenter.h"
#include <allegro5/allegro_ttf.h>
#include <cmath>
#include <cstdio>

ALLEGRO_FONT* FontCenter::load(const std::vector<std::string>& paths, int size, std::string* chosen) {
    for (const auto& p : paths) {
        ALLEGRO_FONT* f = al_load_ttf_font(p.c_str(), size, 0);
        if (f) {
            if (chosen) *chosen = p;
            return f;
        }
    }
    fprintf(stderr, "找不到字型，請把字型檔放在 assets/font.ttf\n");
    return al_create_builtin_font();
}

bool FontCenter::init() {
    // 依序嘗試：專案內字型 → Windows 內建 → 其他系統
    std::vector<std::string> bold = {
        "assets/fonts/GenSenRounded2TW-B.otf", "C:/Windows/Fonts/msjhbd.ttc", "C:/Windows/Fonts/msjh.ttc",
        "/System/Library/Fonts/PingFang.ttc", "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc"};
    std::vector<std::string> regular = {
        "assets/fonts/GenSenRounded2TW-M.otf", "C:/Windows/Fonts/msjh.ttc", "C:/Windows/Fonts/msjhbd.ttc",
        "/System/Library/Fonts/PingFang.ttc", "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"};
    std::vector<std::string> number = {"assets/number.ttf", "C:/Windows/Fonts/ariblk.ttf", "C:/Windows/Fonts/arialbd.ttf"};
    number.insert(number.end(), bold.begin(), bold.end());
    std::vector<std::string> serif = {"assets/serif.ttf", "C:/Windows/Fonts/cambriab.ttf", "C:/Windows/Fonts/georgiab.ttf", "C:/Windows/Fonts/timesbd.ttf"};
    serif.insert(serif.end(), number.begin(), number.end());

    // 載入一個角色，順便記下檔名和字級（atScale 重新載入時要用）
    auto set = [this](FontRole r, const std::vector<std::string>& list, int size) {
        int i = (int)r;
        fonts[i] = load(list, size, &paths[i]);
        sizes[i] = size;
    };
    set(FontRole::Title, bold, 62);
    set(FontRole::Big, bold, 34);
    set(FontRole::Mid, bold, 22);
    set(FontRole::Small, regular, 18);
    set(FontRole::Tiny, bold, 15);
    set(FontRole::Huge, number, 96);
    set(FontRole::Num, number, 26);
    set(FontRole::Serif, serif, 28);
    set(FontRole::SerifSmall, serif, 19);
    set(FontRole::SerifTiny, serif, 13);
    set(FontRole::SerifBig, serif, 44);
    set(FontRole::Body, regular, 18);
    set(FontRole::Heading, bold, 20);
    set(FontRole::HeadingBig, bold, 29);
    set(FontRole::Display, bold, 54);
    set(FontRole::ButtonSmall, bold, 16);
    return true;
}

ALLEGRO_FONT* FontCenter::atScale(ALLEGRO_FONT* f, float scale, float& leftover) {
    leftover = scale;
    int role = -1;
    for (int i = 0; i < (int)FontRole::Count; ++i)
        if (fonts[i] == f) role = i;
    if (role < 0 || paths[role].empty() || scale <= 0) return f;   // 不是我們載入的字型：照舊用縮放
    // 字級只取「每級差 8%」的幾種大小（飛行中的卡片大小一直在變，不然每一幀都要載入新字型）
    float step = std::round(std::log(scale) / std::log(1.08f));
    int want = (int)std::lround(sizes[role] * std::pow(1.08f, step));
    if (want < 6) want = 6;
    if (want > 200) want = 200;
    if (std::fabs(want / (float)sizes[role] - 1) < 0.04f) return f;
    auto key = std::make_pair(role, want);
    auto it = sized.find(key);
    ALLEGRO_FONT* g = nullptr;
    if (it != sized.end()) g = it->second;
    else {
        g = al_load_ttf_font(paths[role].c_str(), want, 0);
        sized[key] = g;   // 載入失敗也記下來（nullptr），下次不再重試
    }
    if (!g) return f;
    leftover = scale * sizes[role] / (float)want;
    return g;
}

void FontCenter::shutdown() {
    for (auto& f : fonts) {
        if (f) al_destroy_font(f);
        f = nullptr;
    }
    for (auto& kv : sized)
        if (kv.second) al_destroy_font(kv.second);
    sized.clear();
    for (auto& kv : files)
        if (kv.second) al_destroy_font(kv.second);
    files.clear();
}

ALLEGRO_FONT* FontCenter::file(const std::string& path, int size) {
    auto key = std::make_pair(path, size);
    auto it = files.find(key);
    if (it != files.end()) return it->second;
    ALLEGRO_FONT* f = al_load_ttf_font(path.c_str(), size, 0);
    files[key] = f;   // 失敗也記下來（nullptr），避免每幀重試
    return f;
}
