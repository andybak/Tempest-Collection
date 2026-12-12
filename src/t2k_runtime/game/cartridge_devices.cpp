#include "cartridge_devices.h"
#include <stdexcept>

namespace tempest2000 {
CartridgeDevices::CartridgeDevices(VideoRegion region) : clocks_(region),region_(region) {}
uint16_t CartridgeDevices::read_video_config() {return region_==VideoRegion::Ntsc?16:0;}
uint32_t CartridgeDevices::scan_row(uint16_t select) {return controllers.scan_row(select);}
void CartridgeDevices::write_palette(unsigned index,uint16_t value) {palette.at(index)=value;}
void CartridgeDevices::write_background(uint32_t value) {background_colour=uint16_t(value>>16);}

void CartridgeDevices::write_interrupt_register(GameAddress address,uint16_t value) {
    if(address==0xf000e0) {
        enabled_=value&0xff;
        pending_&=~(value>>8);
    } else if(address!=0xf000e2)throw std::invalid_argument("Unknown cartridge interrupt register");
}

void CartridgeDevices::write_word(GameAddress address,uint16_t value) {
    if(address>=0xf00400 && address<0xf00600 && !(address&1)) {
        write_palette((address-0xf00400)/2,value);
        return;
    }
    switch(address) {
    case 0xf00050:prescaler_=value;clocks_.set_controller_timer(prescaler_,divider_);break;
    case 0xf00052:divider_=value;clocks_.set_controller_timer(prescaler_,divider_);break;
    case 0xf00058:background_colour=value;break;
    case 0xf000e0:write_interrupt_register(address,value);break;
    // Fixed display and joystick setup. Raster geometry is selected by region.
    case 0xf00024:case 0xf00028:case 0xf00038:case 0xf0003a:case 0xf0003c:
    case 0xf00048:case 0xf0004e:case 0xf14000:break;
    default:throw std::invalid_argument("Unknown cartridge word register");
    }
}
void CartridgeDevices::write_long(GameAddress address,uint32_t value) {
    switch(address) {
    case 0xf1a150:clocks_.set_serial_divider(uint8_t(value));break;
    case 0xf1a114:dsp_running_=(value&1)!=0;break;
    case 0xf0002a:border_colour=value;break;
    // The native mixer and rendering routines directly implement the programs
    // whose entry point, bus endianness and mode the cartridge sets here.
    case 0xf00020:case 0xf0210c:case 0xf1a100:case 0xf1a10c:
    case 0xf1a110:case 0xf1a154:break;
    default:throw std::invalid_argument("Unknown cartridge long register");
    }
}
CartridgeClockStep CartridgeDevices::step(GameMemory& memory) {
    CartridgeClockStep result{clocks_.next_event(),{}};
    if(result.event.serial_sample && dsp_running_){
        if(host_mixer_){
            host_mixer_->mix_interval(memory,clocks_.master_hz(),clocks_.serial_period());
            if(observer_)for(auto sample:host_mixer_->samples)observer_->host_audio(sample);
        }else result.sample=mix_audio_sample(memory);
    }
    if(result.event.vertical_blank)pending_|=1;
    if(result.event.controller_timer)pending_|=8;
    if(result.event.game_update)game_pending_=true;
    if(observer_)observer_->clock_edge(result);
    const bool game_due=native_timing_ && game_pending_ && (enabled_&1);
    if(!in_interrupt_ && ((pending_&enabled_) || game_due)){
        in_interrupt_=true;
        const uint16_t interrupt=(pending_&enabled_)?pending_:0;
        const bool update=native_timing_?game_due:(interrupt&1)!=0;
        if(update){game_pending_=false;last_game_update_=now();}
        try{run_frame_interrupt(memory,*this,interrupt,update);}
        catch(...){in_interrupt_=false;throw;}
        in_interrupt_=false;
        if(native_timing_ && (interrupt&8) && observer_)observer_->input_updated();
        if(native_timing_ && update && observer_)observer_->game_updated();
    }
    if(result.event.vertical_blank && observer_)observer_->display_refresh();
    if(native_timing_ && observer_)observer_->after_events(now());
    return result;
}
}
