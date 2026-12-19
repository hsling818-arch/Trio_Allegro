#ifndef CORE_SOUNDCENTER_H
#define CORE_SOUNDCENTER_H

#include "SoundFX.h"

// SoundCenter：音效資源中心（Singleton）
// 播放音效：
//      SoundCenter::get().play(SoundFX::Click);
class SoundCenter {
public:
    static SoundCenter& get() {
        static SoundCenter instance;
        return instance;
    }
    bool init() { return fx.init(); }
    void shutdown() { fx.shutdown(); }
    void play(SoundFX::Id id, float gain = 1.f, float speed = 1.f) { fx.play(id, gain, speed); }
    void music(SoundFX::Track t) { fx.playMusic(t); }   // 每款遊戲一首主題曲（換場景時呼叫）
    void update(float dt) { fx.update(dt); }
    void toggleMute() { fx.setMuted(!fx.isMuted()); }
    bool muted() const { return fx.isMuted(); }
    SoundFX& raw() { return fx; }

private:
    SoundCenter() = default;
    SoundFX fx;
};

#endif
