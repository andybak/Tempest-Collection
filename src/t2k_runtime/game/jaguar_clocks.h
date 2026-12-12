#pragma once
#include <cstdint>

namespace tempest2000 {
enum class VideoRegion { Ntsc, Pal };
struct ClockEvent {
    uint64_t cycle;
    bool serial_sample;
    bool controller_timer;
    bool vertical_blank;
    bool game_update=false;
};

// All deadlines share the Jaguar master clock. CPU and GPU work can run up to
// the next deadline without assuming that a framebuffer was ready at VBlank.
class JaguarClocks {
public:
    explicit JaguarClocks(VideoRegion region);
    void enable_game_clock();
    void schedule_contact(uint64_t deadline){contact_=deadline;}
    void set_controller_timer(uint16_t prescaler,uint16_t divider);
    void set_serial_divider(uint8_t divider);
    uint32_t master_hz() const {return master_hz_;}
    uint32_t serial_period() const {return uint32_t(serial_period_);}
    uint64_t now() const {return now_;}
    uint64_t next_deadline() const;
    void advance_between_events(uint64_t cycle);
    ClockEvent next_event();
    template<class A> void state(A& a){   // save states (state_archive.h)
        a.same(master_hz_,"video region");
        a.pod(game_);a.pod(contact_);a.pod(game_hz_);a.pod(game_remainder_);a.pod(video_numerator_);
        a.pod(video_denominator_);a.pod(video_remainder_);a.pod(now_);a.pod(video_);a.pod(serial_);a.pod(timer_);
        a.pod(serial_period_);a.pod(timer_period_);
    }
private:
    void schedule_video();
    void schedule_game();
    uint64_t game_=0,contact_=0;
    uint32_t game_hz_=0,game_remainder_=0;
    uint32_t master_hz_,video_numerator_,video_denominator_,video_remainder_=0;
    uint64_t now_=0,video_=0,serial_=0,timer_=0;
    uint64_t serial_period_=0,timer_period_=0;
};
}
