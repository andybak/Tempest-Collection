#include "audio_mixer.h"
#include <algorithm>
#include <array>
#include <bit>

namespace tempest2000 {
namespace {
int sample_byte(GameMemory& m,GameAddress address) {
    return std::bit_cast<int8_t>(m.read_byte(address));
}

int voice_sample(GameMemory& m,unsigned channel,uint64_t offset,uint64_t period,bool commit) {
    const auto voice = 0xf1b800+32*channel;
    constexpr uint32_t stopped = 0xfffffffc;
    const auto volume = m.read_long(voice+4);
    const auto increment=m.read_long(voice+12);
    const auto advance=commit?increment:uint32_t(uint64_t(increment)*offset/period);
    auto phase=m.read_long(voice+24)+advance;
    auto base=m.read_long(voice+16);
    if ((m.read_long(voice+8)-phase) & 0x80000000) {
        if (!(volume & 0x80000000)) {
            if(commit)m.write_long(voice,stopped);
            return 0;
        }
        phase=0;
        base=m.read_long(voice+28);
        if(commit){
            m.write_long(voice+8,m.read_long(voice+20));
            m.write_long(voice+16,base);
        }
    }
    if(commit)m.write_long(voice+24,phase);
    const auto src = base+(phase>>8);
    int pcm = sample_byte(m,src)*256;
    if (channel < 4) {
        const int fraction = phase & 255;
        pcm = sample_byte(m,src)*(255-fraction) + sample_byte(m,src+1)*fraction;
    }
    const int gain = std::bit_cast<int16_t>(uint16_t(volume));
    return (pcm*gain)>>15;
}

int16_t output_word(int64_t accumulator) {
    const auto low = std::bit_cast<int32_t>(static_cast<uint32_t>(accumulator));
    return static_cast<int16_t>(std::clamp(low>>15,-32768,32767));
}

StereoSample mix_frame(GameMemory& m,uint64_t offset,uint64_t period,bool commit) {
    const auto enabled = m.read_long(0xf1b358);
    std::array<int,6> voices{};
    for (unsigned ch=0; ch<voices.size(); ++ch)
        if ((enabled & (1u<<ch)) && m.read_long(0xf1b800+32*ch)!=0xfffffffc)
            voices[ch] = voice_sample(m,ch,offset,period,commit);
    const bool mono = m.read_long(0xf1b35c)!=0;
    const auto outside = voices[0]+voices[3], inside = voices[1]+voices[2];
    const auto centered = (voices[4]+voices[5])*int64_t(0x3fff);
    const int wide = mono ? 0x3fff : 0x6000;
    const int narrow = mono ? 0x3fff : 0x1fff;
    return {output_word(centered + int64_t(wide)*outside + int64_t(narrow)*inside),
            output_word(centered + int64_t(narrow)*outside + int64_t(wide)*inside)};
}
}

StereoSample mix_audio_sample(GameMemory& m){
    return mix_frame(m,1,1,true);
}
StereoSample HostAudioMixer::mix_effects(GameMemory& m,StereoSample music,uint64_t offset,uint64_t period,bool commit,bool emit){
    float left=music.left,right=music.right;
    if(!m.effects.enabled)return music;
    for(unsigned i=0;i<m.effects.voices.size();++i){
        auto& voice=m.effects.voices[i];
        if(!voice.playing)continue;
        uint32_t phase=voice.phase+uint32_t(uint64_t(voice.pitch)*offset/period);
        auto base=voice.base;
        if(phase>voice.length){
            if(!(voice.volume&0x80000000u)){
                if(commit)voice.playing=false;
                continue;
            }
            phase=0;base=voice.loop_base;
            if(commit){voice.length=voice.loop_length;voice.base=base;}
        }
        if(commit)voice.phase=phase;
        if(!emit)continue;
        const float sample=float(sample_byte(m,base+(phase>>8))*256)*int16_t(voice.volume)/32768.f;
        if(!m.effects.spatial || !voice.positioned){left+=sample*EffectVoice::native_gain;right+=sample*EffectVoice::native_gain;continue;}
        auto& ear=ears_[i];
        if(ear.serial!=voice.serial){
            ear={};ear.serial=voice.serial;
            ear.left=voice.left;ear.right=voice.right;ear.pan=voice.pan;ear.brightness=voice.brightness;
        }else if(voice.flyby){
            const float step=std::min(1.f,250.f/rate_);
            ear.left+=(voice.left-ear.left)*step;ear.right+=(voice.right-ear.right)*step;
            ear.pan+=(voice.pan-ear.pan)*step;ear.brightness+=(voice.brightness-ear.brightness)*step;
        }
        ear.line[ear.cursor]=sample;
        const float delay=std::min(126.f,std::abs(ear.pan)*(.00052f*rate_));
        const auto whole=unsigned(delay);
        const float first=ear.line[(ear.cursor-whole)&127];
        const float delayed=first+(ear.line[(ear.cursor-whole-1)&127]-first)*(delay-whole);
        ear.cursor=(ear.cursor+1)&127;
        // A one-pole low pass shadows the far ear and darkens sources behind the listener.
        const float shadow=.62f*std::abs(ear.pan);
        auto filter=[&](float input,float& low,float tone){
            const float pole=90000.f*tone*tone/rate_;
            low+=(input-low)*(pole/(1.f+pole));return low;
        };
        left+=ear.left*filter(ear.pan>0?delayed:sample,ear.low_left,ear.brightness*(ear.pan>0?1-shadow:1));
        right+=ear.right*filter(ear.pan<0?delayed:sample,ear.low_right,ear.brightness*(ear.pan<0?1-shadow:1));
    }
    // Preserve the stereo image at loud peaks when several effects coincide.
    const float peak=std::max(std::abs(left),std::abs(right));
    if(peak>30000.f && (left!=music.left || right!=music.right)){
        const float excess=peak-30000.f;
        const float gain=(30000.f+excess/(1.f+excess/2767.f))/peak;
        left*=gain;right*=gain;
    }
    return {int16_t(std::clamp(left,-32768.f,32767.f)),int16_t(std::clamp(right,-32768.f,32767.f))};
}
void HostAudioMixer::mix_interval(GameMemory& m,uint32_t master_hz,uint32_t cycles){
    samples.clear();
    const uint64_t period=uint64_t(cycles)*rate_;
    // Express the host sample clock in Jaguar master cycles times the host
    // rate. Carry the remainder through rows, loops, and video refreshes.
    uint64_t offset=master_hz-remainder_;
    while(offset<period){
        samples.push_back(mix_effects(m,mix_frame(m,offset,period,false),offset,period,false,true));
        offset+=master_hz;
    }
    const auto endpoint=mix_effects(m,mix_audio_sample(m),1,1,true,offset==period);
    if(offset==period)samples.push_back(endpoint);
    remainder_=(remainder_+period)%master_hz;
}
}
