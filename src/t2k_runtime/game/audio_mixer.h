#pragma once
#include "game_memory.h"

namespace tempest2000 {
struct StereoSample { int16_t left, right; };
StereoSample mix_audio_sample(GameMemory&);
class HostAudioMixer {
    struct EarHistory {
        std::array<float,128> line{};
        unsigned cursor=0;
        uint64_t serial=0;
        float left=0,right=0,pan=0,brightness=1,low_left=0,low_right=0;
    };
    std::array<EarHistory,16> ears_{};
    StereoSample mix_effects(GameMemory&,StereoSample,uint64_t offset,uint64_t period,bool commit,bool emit);
    unsigned rate_;
    uint64_t remainder_=0;
public:
    static constexpr unsigned preferred_rate=48000;
    explicit HostAudioMixer(unsigned rate=preferred_rate):rate_(rate){}
    std::vector<StereoSample> samples;
    template<class A> void state(A& a){a.pod(ears_);a.pod(remainder_);if(A::loading)samples.clear();}
    void mix_interval(GameMemory&,uint32_t master_hz,uint32_t cycles);
};
}
