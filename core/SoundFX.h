#ifndef SOUNDFX_H
#define SOUNDFX_H

#include <allegro5/allegro.h>
#include <allegro5/allegro_audio.h>

// 音效和背景音樂。音效是 assets/sound/ 的 wav，音樂是 assets/music/ 的 ogg
class SoundFX {
public:
    enum Id { Hover, Click, Flip, Deal, Match, Trio, Fail, Win, Turn, Aim, Snap, Count };
    enum Track { HubMusic, TrioMusic, BlockMusic, PondMusic, TraderMusic, AuctionMusic, TrackCount };

    bool init();                // 沒有音效卡就回傳 false，遊戲照樣能玩
    void shutdown();
    void play(Id id, float gain = 1.f, float speed = 1.f);
    void playMusic(Track t);    // 換成某款遊戲的音樂和音效
    void update(float dt);      // 音樂淡入
    void setMuted(bool m) { muted = m; }
    bool isMuted() const { return muted; }

private:
    bool ok = false;
    bool muted = false;
    ALLEGRO_SAMPLE* samples[TrackCount][Count] = {};   // [遊戲][音效]
    ALLEGRO_AUDIO_STREAM* music = nullptr;             // 正在播的音樂
    const char* musicFile = "";
    int theme = HubMusic;       // 目前是哪款遊戲
    float volume = 0;           // 目前的音樂音量
};

#endif