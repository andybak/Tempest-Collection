#include "jaguar_clocks.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace tempest2000 {
JaguarClocks::JaguarClocks(VideoRegion region) {
    const bool pal=region==VideoRegion::Pal;
    master_hz_=pal?26593900:26590906;
    video_numerator_=pal?1:1001;
    video_denominator_=pal?50:60000;
    schedule_video();
}
void JaguarClocks::schedule_video() {
    const uint64_t clocks=uint64_t(master_hz_)*video_numerator_+video_remainder_;
    video_+=clocks/video_denominator_;
    video_remainder_=uint32_t(clocks%video_denominator_);
}
void JaguarClocks::enable_game_clock(){
    if(game_hz_)return;
    game_hz_=60;
    game_=now_;
    schedule_game();
}
void JaguarClocks::schedule_game(){
    const uint32_t clocks=master_hz_+game_remainder_;
    game_+=clocks/game_hz_;
    game_remainder_=clocks%game_hz_;
}
void JaguarClocks::set_controller_timer(uint16_t prescaler,uint16_t divider) {
    timer_period_=(uint64_t(prescaler)+1)*(uint64_t(divider)+1);
    timer_=now_+timer_period_;
}
void JaguarClocks::set_serial_divider(uint8_t divider) {
    serial_period_=64*(uint64_t(divider)+1);
    serial_=now_+serial_period_;
}
uint64_t JaguarClocks::next_deadline() const {
    constexpr auto disabled=std::numeric_limits<uint64_t>::max();
    return std::min({video_,contact_?contact_:disabled,game_hz_?game_:disabled,timer_period_?timer_:disabled,serial_period_?serial_:disabled});
}
void JaguarClocks::advance_between_events(uint64_t cycle) {
    if(cycle<now_ || cycle>=next_deadline())throw std::invalid_argument("Time crosses a pending Jaguar device event");
    now_=cycle;
}
ClockEvent JaguarClocks::next_event() {
    now_=next_deadline();
    ClockEvent event{now_,serial_period_ && now_==serial_,timer_period_ && now_==timer_,now_==video_,game_hz_ && now_==game_};
    if(now_==contact_)contact_=0;
    if(event.game_update)schedule_game();
    if(event.serial_sample)serial_+=serial_period_;
    if(event.controller_timer)timer_+=timer_period_;
    if(event.vertical_blank)schedule_video();
    return event;
}
}
