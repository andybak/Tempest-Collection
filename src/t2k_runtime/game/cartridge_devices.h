#pragma once
#include "audio_mixer.h"
#include "cartridge_boot.h"
#include "frame_interrupt.h"
#include "jaguar_clocks.h"
#include "object_scanout.h"
#include <optional>

namespace tempest2000 {
struct CartridgeClockStep {
    ClockEvent event;
    std::optional<StereoSample> sample;
};

class CartridgeDeviceObserver {
public:
    virtual ~CartridgeDeviceObserver()=default;
    virtual void host_audio(StereoSample) {}
    virtual void clock_edge(const CartridgeClockStep&)=0;
    virtual void display_refresh()=0;
    virtual void input_updated() {}
    virtual void game_updated() {}
    virtual void after_events(uint64_t) {}
};

// Device connections used by the retail program. Foreground progress is driven
// separately so a long draw can span multiple video and controller interrupts.
class CartridgeDevices final : public StartupDevices, public FrameDevices {
public:
    explicit CartridgeDevices(VideoRegion region);
    void schedule_contact(uint64_t time){clocks_.schedule_contact(time);}
    bool handling_interrupt() const{return in_interrupt_;}
    void enable_host_audio(unsigned rate){host_mixer_.emplace(rate);}
    void enable_game_clock(){clocks_.enable_game_clock();native_timing_=true;}
    uint64_t last_game_update() const{return last_game_update_;}
    void set_observer(CartridgeDeviceObserver* observer){observer_=observer;}
    CartridgeClockStep step(GameMemory&);
    // The caller can deliver sound as the CPU waits for a drawing operation.
    template<class Consumer>
    void advance_to(GameMemory& memory,uint64_t cycle,Consumer consume){
        while(clocks_.next_deadline()<=cycle)consume(step(memory));
        if(cycle>now())clocks_.advance_between_events(cycle);
    }
    uint64_t now() const {return clocks_.now();}
    ControllerMatrix controllers;
    JaguarPalette palette{};
    uint32_t border_colour=0;
    uint16_t background_colour=0;
    uint16_t read_video_config() override;
    uint32_t scan_row(uint16_t select) override;
    void write_word(GameAddress,uint16_t) override;
    void write_long(GameAddress,uint32_t) override;
    void write_background(uint32_t) override;
    void write_palette(unsigned,uint16_t) override;
    void write_interrupt_register(GameAddress,uint16_t) override;
    template<class A> void state(A& a){
        a.pod(controllers.pads);a.pod(palette);a.pod(border_colour);a.pod(background_colour);
        a.same(region_,"video region");
        bool mixer=bool(host_mixer_);a.same(mixer,"sound setup");if(host_mixer_)host_mixer_->state(a);
        clocks_.state(a);
        a.pod(prescaler_);a.pod(divider_);a.pod(enabled_);a.pod(pending_);
        a.same(native_timing_,"timing mode");a.pod(game_pending_);a.pod(last_game_update_);
        a.pod(dsp_running_);a.pod(in_interrupt_);
    }
private:
    std::optional<HostAudioMixer> host_mixer_;
    JaguarClocks clocks_;
    VideoRegion region_;
    uint16_t prescaler_=0,divider_=0,enabled_=0,pending_=0;
    CartridgeDeviceObserver* observer_=nullptr;
    bool native_timing_=false,game_pending_=false;
    uint64_t last_game_update_=0;
    bool dsp_running_=false,in_interrupt_=false;
};
}
