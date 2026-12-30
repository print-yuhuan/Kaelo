#pragma once
#include "controls.hpp"
#include <mmsystem.h>

namespace desktop::viewer {
// Own the buffer until the audio driver has released it. The session may have
// already switched files by the time the next frame is composed.
class Player {
    HWAVEOUT output = nullptr;
    WAVEHDR header{};
    std::vector<Byte> samples;
    unsigned rate = 0;
public:
    Player() = default;
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    ~Player() { stop(); }
    bool active() const { return output != nullptr; }
    void stop() {
        if (!output) return;
        waveOutReset(output);
        waveOutUnprepareHeader(output,&header,sizeof(header));
        waveOutClose(output);
        output = nullptr;
        header = {};
        std::vector<Byte>().swap(samples);
    }
    bool play(const SoundSample& sound) {
        stop();
        samples = sound.pcm;
        const WORD frame = WORD(sound.channels*sound.bits/8);
        rate = sound.rate;
        WAVEFORMATEX format{WAVE_FORMAT_PCM,WORD(sound.channels),rate,rate*frame,
                            frame,WORD(sound.bits),0};
        if (waveOutOpen(&output,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) {
            output = nullptr;
            samples.clear();
            return false;
        }
        header.lpData = reinterpret_cast<LPSTR>(samples.data());
        header.dwBufferLength = DWORD(samples.size());
        if (waveOutPrepareHeader(output,&header,sizeof(header))==MMSYSERR_NOERROR &&
            waveOutWrite(output,&header,sizeof(header))==MMSYSERR_NOERROR) return true;
        stop();
        return false;
    }
    double position() {
        if (!output) return 0;
        if (header.dwFlags & WHDR_DONE) { stop(); return 0; }
        MMTIME t{};
        t.wType = TIME_SAMPLES;
        if (waveOutGetPosition(output,&t,sizeof(t))!=MMSYSERR_NOERROR) return 0;
        if (t.wType==TIME_SAMPLES) return double(t.u.sample)/rate;
        if (t.wType==TIME_MS) return double(t.u.ms)/1000;
        return 0;
    }
};
inline Player player;
inline string duration(double seconds) {
    char time[32]{};
    sprintf_s(time,"%02d:%02d.%d",int(seconds)/60,int(seconds)%60,int(seconds*10)%10);
    return time;
}
inline void audio(Ui& u,float x,float y,float w,float h) {
    const auto& sound=session.contents.sound;
    const double seconds=sound.seconds(), elapsed=std::min(player.position(),seconds);
    const float step=(w-48)/sound.levels.size();
    const float middle=y+h*.55f;
    box(u,"preview.wave",x,y,w,h,"#F4F8FF",10);
    if(h>150) {
        icon(u,"preview.sound","sound",x+22,y+19,20);
        label(u,"preview.audioFormat","PCM   ·   "+to_string(sound.rate)+" Hz   ·   "+
              to_string(sound.bits)+" 位   ·   "+(sound.channels==1?"单声道":"双声道"),x+51,y+12,w-72,34,14,sub);
    }
    for(size_t i=0;i<sound.levels.size();++i) {
        const float height=std::max(3.f,sound.levels[i]*h*.5f);
        box(u,"preview.peak."+to_string(i),x+24+i*step,middle-height/2,step*.65f,height,
            i*step<(w-48)*elapsed/seconds?green:blue,step*.31f);
    }
    meter(u,"preview.progress",x+24,y+h-25,w-48,4,float(elapsed/seconds));
    const bool active=player.active();
    button(u,"preview.play",active?"stop":"play",active?"停止":"播放",x,y+h+10,96,34,[]{
        if(player.active()) player.stop();
        else if(!player.play(session.contents.sound)) alert(L"无法播放这段音频，请检查输出设备或音频格式。");
    },Soft);
    label(u,"preview.time",duration(elapsed)+"  /  "+duration(seconds),x+111,y+h+10,w-111,34,14,sub);
    if(active) u.rect("preview.sound.timer").size(1,1).color(clear).onTimer(.06f,[]{}).build();
}
} // namespace desktop::viewer
