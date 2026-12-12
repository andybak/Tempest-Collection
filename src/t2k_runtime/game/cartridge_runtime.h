#pragma once
#include "native_buffers.h"
#include <deque>
#include "feedback_pass.h"
#include "cartridge_devices.h"
#include "elapsed_motion.h"
#include "native_player.h"
#include "cartridge_session.h"

namespace tempest2000 {
// Output is delivered at the cartridge's device deadlines, including while
// the foreground is waiting for a drawing operation.
class CartridgeOutput {
public:
    virtual ~CartridgeOutput()=default;
    virtual void video(std::span<const uint16_t> cry,ControllerMatrix& input)=0;
    virtual void sample_input(GameMemory&,ControllerMatrix&) {}
    virtual void audio(StereoSample sample)=0;
    // Millihertz; zero selects the cartridge reference presentation.
    virtual bool enhanced_graphics() const{return true;}
    virtual bool gpu_frames() const{return false;}
    virtual TriangleRasterizer* triangle_renderer(){return nullptr;}
    virtual FeedbackShader* feedback_shader(){return nullptr;}
    virtual FeedbackShader* menu_shader(){return feedback_shader();}
    virtual unsigned host_mix_rate() const{return 0;}
    virtual unsigned viewport_width(unsigned original) const{return original;}
    // (collection) the title's swirl (its feedback history) in the wide view too (Remaster); 4:3 otherwise
    virtual bool wide_title() const{return false;}
    virtual unsigned framebuffer_scale() const{return 0;}
    virtual void display_frame(const FrameImage&) {}
    virtual bool enhanced_models() const{return true;}
    virtual bool enhanced_web() const{return false;}
    virtual bool enhanced_stars() const{return false;}
    virtual unsigned display_rate() const {return 0;}
    virtual void logic_refresh(uint64_t,unsigned) {}
    virtual bool present_at(uint64_t,unsigned) {return true;}
    virtual void display_picture(std::span<const uint16_t>) {}
};

class CartridgeRuntime final : private GpuWait,private CartridgeDeviceObserver {
public:
    CartridgeRuntime(std::span<const uint8_t> rom,VideoRegion,CartridgeEeprom&,CartridgeOutput&);
    void save_state(std::vector<uint8_t>& out);
    void load_state(std::span<const uint8_t> data);
    void set_claw_input(ClawInput* input,ClawInput* second=nullptr){memory_.claw_input=input;memory_.second_claw_input=second;}
    void step_foreground();
    const GameMemory& memory() const {return memory_;}
    const CartridgeSession& session() const {return session_;}
    uint64_t now() const {return devices_.now();}
private:
    void host_audio(StereoSample sample) override{output_.audio(sample);}
    void clock_edge(const CartridgeClockStep&) override;
    void display_refresh() override;
    void wait_until(uint64_t);
    bool history_pass(GameMemory&,GameAddress,GameAddress,unsigned,const FeedbackMap&) override;
    bool present_history(uint64_t);
    void capture_history();
    struct LogoPose { double x=0,y=0,cx=0,cy=0; bool game_over=false; };
    struct HistoryStep {
        unsigned scale=1;
        FeedbackMap map{};
        FrameImage source,prior;
        LogoPose logo_from,logo_to;
        GameAddress page=0,callback=0;
        uint64_t start=0,end=0;
    };
    void paint_logo(FrameImage&,LogoPose);
    void finish_menu_warp(GameMemory&);
    HistoryStep pending_history_;
    std::deque<HistoryStep> published_history_;
    GameAddress feedback_page_=0,feedback_callback_=0;
    uint64_t last_publication_=0;
    LogoPose last_logo_;
    FrameImage feedback_picture_,preview_picture_,menu_texture_,menu_lines_;
    std::vector<uint32_t> logo_texture_,game_over_texture_;
    std::array<uint8_t,0xef96-0xeb20> feedback_list_{};
    void cpu_blit_wait() override {wait_until(blitter_ready_);resume_cpu();}
    void resume_cpu();
    template<class A> void state(A&);
    void reset_graphics();
    void restore_hud_pyramids();   // (collection)
    void ram_up_to_date();
    void configure_graphics();
    void input_updated() override;
    void schedule_contacts();
    uint64_t contact_time_=0;
    GameAddress contact_object_=no_object;
    void game_updated() override;
    void after_events(uint64_t cycle) override;
    void service_presentation(uint64_t cycle);
    void gpu_cycles(uint32_t cycles) override {wait_until(now()+cycles);}
    void blit(const BlitWork&) override;
    void submitting(GameMemory&,GameAddress,uint32_t) override;
    void starting(GameMemory&,GameAddress,uint32_t) override;
    void completed(GameMemory&,GameAddress,uint32_t) override;
    GameMemory memory_;
    CartridgeDevices devices_;
    CartridgeEeprom& save_;
    CartridgeOutput& output_;
    CartridgeSession session_;
    bool booted_=false;
    const unsigned original_width_,height_;
    unsigned width_,master_hz_;
    ElapsedMotion motion_,scene_motion_;
    NativePlayer player_;
    unsigned display_millihz_=0;
    bool native_timing_=false;
    uint64_t next_picture_=0,display_remainder_=0,last_refresh_=0;
    std::optional<NativeBuffers> buffers_,scene_buffers_,drawing_buffers_;
    FrameImage displayed_,sampled_;
    std::vector<GameAddress> scan_sources_;
    std::vector<uint32_t> scan_mixed_;
    void scan(GameMemory&,const JaguarPalette&,uint16_t,std::vector<uint16_t>&,FrameImage&);
    GameAddress menu_picture_=0;
    uint32_t credits_phase_=0;
    uint64_t credits_origin_=0,credits_period_=0;
    bool bonus_picture_=false;
    uint32_t last_ring_=0;
    uint64_t ring_origin_=0,ring_period_=0;
    std::optional<GameMemory> scene_,drawing_;
    JaguarPalette scene_palette_{};
    uint16_t scene_background_=0;
    std::vector<uint16_t> modern_screen_;
    std::vector<uint16_t> screen_;
    uint64_t cpu_ready_=0,blitter_ready_=0,next_command_=0;
    GameAddress program_=0;
};
}
