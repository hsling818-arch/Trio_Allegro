#include "SoundFX.h"
#include <allegro5/allegro_acodec.h>
#include <algorithm>
#include <string>
#include "Config.h"

namespace {
// 檔名的順序要和 SoundFX.h 的 enum 一樣
const char* ID_NAME[SoundFX::Count] = {"hover", "click", "flip", "deal", "match", "trio", "fail", "win", "turn", "aim", "snap"};

// 每款遊戲的音效資料夾、音樂、音樂音量（每首錄音大小聲不同，用音量調成差不多）
struct Theme {
    const char* folder;
    const char* music;
    float volume;
};
const Theme THEME[SoundFX::TrackCount] = {
    {"hub", "assets/music/off_to_osaka.ogg", 0.40f},
    {"trio", "assets/music/no_frills_salsa.ogg", 0.52f},
    {"workshop", "assets/music/off_to_osaka.ogg", 0.40f},   // 方塊計畫和大廳用同一首
    {"turtle", "assets/music/carpe_diem.ogg", 0.29f},
    {"trader", "assets/music/the_entertainer.ogg", 0.27f},
    {"trader", "assets/music/speakeasy.ogg", 0.13f},        // 拍賣會和期貨商人用同一套音效
};
}  // namespace

bool SoundFX::init() {
    if (!al_install_audio() || !al_init_acodec_addon() || !al_reserve_samples(24)) return false;
    for (int t = 0; t < TrackCount; ++t)
        for (int i = 0; i < Count; ++i) {
            std::string path = std::string("assets/sound/") + THEME[t].folder + "/" + ID_NAME[i] + ".wav";
            if (al_filename_exists(path.c_str())) samples[t][i] = al_load_sample(path.c_str());
        }
    ok = true;
    return true;
}

void SoundFX::shutdown() {
    if (!ok) return;
    if (music) al_destroy_audio_stream(music);
    music = nullptr;
    for (auto& game : samples)
        for (auto& s : game)
            if (s) al_destroy_sample(s);
    al_uninstall_audio();
    ok = false;
}

void SoundFX::play(Id id, float gain, float speed) {
    if (!ok || muted || config::fastForward) return;   // 快轉時不出聲
    ALLEGRO_SAMPLE* s = samples[theme][id];
    if (!s) s = samples[HubMusic][id];                 // 這款遊戲沒有這個音效，就用大廳的
    if (s) al_play_sample(s, gain, 0, speed, ALLEGRO_PLAYMODE_ONCE, nullptr);
}

void SoundFX::playMusic(Track t) {
    if (!ok) return;
    theme = t;
    if (std::string(musicFile) == THEME[t].music) return;   // 同一首就繼續播
    musicFile = THEME[t].music;
    if (music) al_destroy_audio_stream(music);
    music = al_load_audio_stream(musicFile, 4, 4096);
    if (!music) return;
    volume = 0;
    al_set_audio_stream_gain(music, 0);
    al_set_audio_stream_playmode(music, ALLEGRO_PLAYMODE_LOOP);
    al_attach_audio_stream_to_mixer(music, al_get_default_mixer());
}

// 音樂慢慢變大聲；靜音時音量是 0
void SoundFX::update(float dt) {
    if (!music) return;
    float target = THEME[theme].volume;
    volume = std::min(target, volume + target * dt);
    al_set_audio_stream_gain(music, muted ? 0 : volume);
}