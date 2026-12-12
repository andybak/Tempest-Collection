#pragma once
#include "web_picture.h"
#include "blitter_timing.h"

#include <array>
#include <cstdint>
#include <span>
#include <optional>
#include <memory>
#include <stdexcept>
#include <vector>

namespace tempest2000 {

using GameAddress = uint32_t;
inline constexpr GameAddress no_object = 0xffffffffu;

// Native effect voices share the cartridge's sample units (8 fractional bits).
struct EffectVoice {
    static constexpr float native_gain=0x3fff/32768.f;
    uint32_t base=0, length=0, loop_base=0, loop_length=0, phase=0, volume=0, pitch=0;
    uint16_t priority=0, handle=0;
    uint64_t serial=0;
    bool playing=false, positioned=false;
    float left=native_gain,right=native_gain,pan=0,brightness=1;
    int flyby=0;
};
struct NativeEffects {
    std::array<EffectVoice,16> voices{};
    uint64_t serial=0;
    bool enabled=false,spatial=true;
    unsigned limit=16;
    EffectVoice* lowest_priority(){
        EffectVoice* lowest=nullptr;
        for(auto& v:voices)if(v.playing && (!lowest || v.priority<lowest->priority ||
                (v.priority==lowest->priority && v.serial<lowest->serial)))lowest=&v;
        return lowest;
    }
    unsigned active_count()const{
        unsigned n=0;for(const auto& v:voices)n+=v.playing;return n;
    }
    void limit_effects(bool two){
        const unsigned wanted=two?2:16;
        if(limit==wanted)return;
        limit=wanted;
        for(auto count=active_count();count>limit;--count)lowest_priority()->playing=false;
    }
    void stop_all(){for(auto& voice:voices)voice.playing=false;}
};
class GameMemory;
class ElapsedMotion;
struct FeedbackMap;
struct PhotonField;
class NativeBuffers;
struct BonusInput {
    double horizontal=0, vertical=0; // Signed fractions of the course speed limit.
    double spinner_steps=0; // Relative travel in full-speed cartridge frames.
    bool proportional_thrust=false;
};
class ClawInput {
public:
    virtual BonusInput bonus_input(){return {};}
    virtual ~ClawInput()=default;
    virtual std::optional<int32_t> velocity(const GameMemory&,GameAddress claw)=0;
    virtual std::optional<int32_t> velocity_over(const GameMemory& m,GameAddress claw,double){
        return velocity(m,claw);
    }
};
enum class DrawBoundary { SpriteScale, BeamY, BeamCameraY, BeamColour, PixelCameraZ };
class GpuWait {
public:
    virtual ~GpuWait()=default;
    virtual void submitting(GameMemory&,GameAddress,uint32_t) {}
    virtual bool history_pass(GameMemory&,GameAddress,GameAddress,unsigned,const FeedbackMap&){return false;}
    virtual void cpu_blit_wait() {}
    virtual void gpu_cycles(uint32_t) {}
    virtual void blit(const BlitWork&) {}
    virtual void preparing(GameMemory&,DrawBoundary) {}
    virtual void starting(GameMemory&,GameAddress,uint32_t) {}
    virtual void completed(GameMemory&,GameAddress program,uint32_t selector)=0;
};

// Original data addresses remain stable identifiers. This stores game data;
// it does not execute Jaguar instructions or silently service unknown devices.
struct AwardTexels {
    struct Texel {uint16_t column,colour;};
    std::vector<Texel> lit;
    std::vector<unsigned> row_offsets;
};
class GameMemory {
public:
    DrawRole draw_role=DrawRole::other;
    struct RoleScope {
        GameMemory& memory; DrawRole previous;
        RoleScope(GameMemory& m,DrawRole role):memory(m),previous(m.draw_role){m.draw_role=role;}
        ~RoleScope(){memory.draw_role=previous;}
    };
    friend class NativeBuffers;
    static constexpr uint32_t ram_size = 0x200000;
    static constexpr GameAddress cartridge_base = 0x800000;
    static constexpr GameAddress dsp_ram_base = 0xf1b000;
    static constexpr uint32_t dsp_ram_size = 0x2000;
    static constexpr GameAddress gpu_ram_base = 0xf03000;
    static constexpr uint32_t gpu_ram_size = 0x1000;

    struct Write { GameAddress address; uint32_t size; };
    void begin_write_audit();
    std::span<const Write> write_audit() const { return writes_; }

    // Presentation snapshots share the four immutable cartridge images.
    std::shared_ptr<std::array<AwardTexels,4>> award_images=std::make_shared<std::array<AwardTexels,4>>();
    NativeEffects effects;
    // The score sheet is reused for menus. Record corner ownership when HUD art
    // is drawn and discard it when another writer replaces those source pixels.
    static constexpr GameAddress hud_sheet=0x50000;
    std::array<int8_t,384*48> hud_anchors{};
    void anchor_hud(unsigned x,unsigned y,unsigned width,unsigned height,int8_t corner);
    void forget_hud(GameAddress,uint32_t size);
    NativeBuffers* native_buffers=nullptr;
    bool sampling_picture=false,batch_glows=false,batch_pixel_art=false;
    double picture_tick_fraction=0,solid_angle_fraction=0;
    std::span<GameAddress> scan_line,scan_sides;
    bool scanout_read=false;
    std::vector<GameAddress>* scan_sources=nullptr;
    std::vector<uint32_t>* scan_mixed=nullptr;
    PhotonField* photons=nullptr;
    ElapsedMotion* motion=nullptr;
    uint64_t bonus_steering_time=0;
    int64_t bonus_accel_remainder[3]{};
    GameAddress timed_player=no_object;
    ClawInput* claw_input=nullptr;
    ClawInput* second_claw_input=nullptr;
    bool tracks_gpu_time() const {return gpu_wait_!=nullptr;}
    void set_gpu_wait(GpuWait* wait) {gpu_wait_=wait;}
    void prepare_submission(GameAddress program,uint32_t selector) {if(gpu_wait_)gpu_wait_->submitting(*this,program,selector);}
    void spend_gpu_cycles(uint32_t cycles){if(gpu_wait_)gpu_wait_->gpu_cycles(cycles);}
    void issue_blit(BlitTransfer transfer,uint32_t width,uint32_t height) {
        if(gpu_wait_)gpu_wait_->blit({transfer,width,height});
    }
    bool history_pass(GameAddress source,GameAddress dest,unsigned height,const FeedbackMap& map){
        return gpu_wait_ && gpu_wait_->history_pass(*this,source,dest,height,map);
    }
    void wait_for_cpu_blit(){if(gpu_wait_)gpu_wait_->cpu_blit_wait();}
    void prepare_gpu_field(DrawBoundary point) {if(gpu_wait_)gpu_wait_->preparing(*this,point);}
    void begin_gpu_work(GameAddress program,uint32_t selector) {
        if(gpu_wait_)gpu_wait_->starting(*this,program,selector);
    }
    void finish_gpu_work(GameAddress program,uint32_t selector) {
        if(gpu_wait_)gpu_wait_->completed(*this,program,selector);
    }
    explicit GameMemory(std::span<const uint8_t> cartridge);
    uint8_t read_byte(GameAddress address) const;
    uint16_t read_word(GameAddress address) const;
    uint32_t read_long(GameAddress address) const;
    void write_byte(GameAddress address, uint8_t value);
    void write_word(GameAddress address, uint16_t value);
    void write_long(GameAddress address, uint32_t value);
    void clear_ram_longs(GameAddress address,uint32_t count);
    void restore_ram(GameAddress address, std::span<const uint8_t> bytes);
    std::span<const uint8_t> ram_bytes(GameAddress address, uint32_t size) const;
    void restore_region(GameAddress address, std::span<const uint8_t> bytes);
    std::span<const uint8_t> region_bytes(GameAddress address,uint32_t size) const;

    template<class A> void state(A& a){
        a.same(uint32_t(ram_.size()),"RAM size");a.same(uint32_t(dsp_ram_.size()),"DSP RAM size");
        a.same(uint32_t(gpu_ram_.size()),"GPU RAM size");
        a.bytes(ram_.data(),ram_.size());a.bytes(dsp_ram_.data(),dsp_ram_.size());a.bytes(gpu_ram_.data(),gpu_ram_.size());
        a.pod(effects.voices);a.pod(effects.serial);
        a.pod(hud_anchors);a.pod(picture_tick_fraction);a.pod(solid_angle_fraction);
        a.pod(bonus_steering_time);a.pod(bonus_accel_remainder);a.pod(timed_player);
    }
private:
    std::span<const uint8_t> readable(GameAddress address, uint32_t size) const;
    std::span<uint8_t> writable(GameAddress address, uint32_t size);
    void record_write(GameAddress address, uint32_t size);
    GpuWait* gpu_wait_=nullptr;
    bool auditing_ = false;
    std::vector<Write> writes_;
    mutable std::vector<uint8_t> ram_; // CPU-format readback cache for native framebuffer cells.
    std::vector<uint8_t> dsp_ram_;
    std::vector<uint8_t> gpu_ram_;
    std::span<const uint8_t> cartridge_;
};

namespace address {
inline constexpr GameAddress active_objects = 0x847c;
inline constexpr GameAddress free_objects = 0x8480;
inline constexpr GameAddress free_object_counter = 0x847a;
inline constexpr GameAddress spawn_capacity = 0xcac0;
inline constexpr GameAddress objects = 0xcb38;
inline constexpr GameAddress priority_records = 0xe420;
inline constexpr GameAddress free_priority = 0xe820;
inline constexpr GameAddress active_priority = 0xe824;
inline constexpr GameAddress random_position = 0xe84c;
inline constexpr GameAddress random_table = 0x815d46;
inline constexpr GameAddress beastie_count = 0xdb78;
inline constexpr GameAddress beasties = 0xdb7a;
}

} // namespace tempest2000
