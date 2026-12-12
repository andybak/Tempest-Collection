#pragma once
#include "../audio_pace.h"
#include <map>
#include "native_menu_flow.h"
#include "native_media.h"
#include "native_sdl_input.h"
#include "native_collection_config.h"
#include "native_service_journal.h"
#include "native_timing_trace.h"
#include "native_scene_clock.h"
#include "native_timing_profile.h"
#include "native_hud_layout.h"
#include "native_aspect.h"
#include "native_camera.h"
#include <functional>
#include <numeric>
#include <cmath>
#include "../menu.h"
#include "../settings.h"
#include "../t3k_scores.h"
#include "../crt.h"
#include "../pixfont.h"
#include <filesystem>
namespace tempest_native {
class NativeLiveHost final:public NativeMenuHost {
public:
    NativeLiveHost(NativeMedia& media,NativeAudioStreamQueue& stream,NativeAudioBackend& audio,SDL_Window* window,SDL_Renderer* renderer,bool check,bool timed=false):
        media_(media),stream_(stream),audio_(audio),window_(window),renderer_(renderer),check_(check),timed_(timed){
        // Sound: a steady cushion for the device (src/audio_pace.h; it starts the device once the cushion is there).
        device_=audio_pace::Open(32000);
        crt::SetModeDefault(0,1);crt::Init(renderer_);
        epoch_=due_=SDL_GetTicksNS();fineWindowStart_=epoch_;
        if(const char* path=std::getenv("T3K_PROFILE_CSV")){profile_=std::fopen(path,"w");if(!profile_)throw std::runtime_error("Cannot open native profile output");profiling::header(profile_);}

        if(const char* path=std::getenv("T3K_BENCH_CSV")){bench_=std::fopen(path,"w");if(bench_)std::fprintf(bench_,"frame,divisions,substep,frame_ms,work_ms,scene_hz,rate,presented\n");}
    }
    ~NativeLiveHost(){if(profile_)std::fclose(profile_);if(bench_)std::fclose(bench_);if(scene_)SDL_DestroyTexture(scene_);crt::Shutdown();if(device_)audio_pace::Close();}
    struct Checkpoint{
        uint64_t frames=0,elapsed=0;
        NativeControllerPort record{};NativeMouseSpinner::Checkpoint mouse{};
        std::vector<NiseStreamRead> pending;
        int32_t mouseDelta=0;
        bool sampled=false,mouseMode=false,reseed=false,naming=false;
        double rate=24,speedFrom=24,speedTo=24;uint64_t reservedPresentationElapsed=0,reservedPresentationDuration=0; // legacy archive slots
        // version 2: the 120 Hz host continuation (virtual clock, step / scene, update counters)
        NativeSceneClock clock;uint64_t authoredFrames=0,sceneFineFrames=0,fineFrames=0,gameplayUpdates=0;
        SimulationStep step{};SceneCadence stepScene{},pendingScene{};
    };
    NativeServiceJournal journal;
    std::function<void()> resumeContinuation;
    std::function<void(int)> stateAction;
    bool checkpoint(Checkpoint& out)const{
        if(active_)return false;
        out={frames_,(pauseStart_?pauseStart_:SDL_GetTicksNS())-epoch_,record_,mouse_.checkpoint(),pending_,mouseDelta_,sampled_,mouseMode_,reseed_,naming_,rate_,speedFrom_,speedTo_,0,0,
             virtualClock_,authoredFrames_,sceneFineFrames_,fineFrames_,gameplayUpdates_,step_,stepScene_,pendingScene_};return true;
    }
    bool restore(const Checkpoint& in){
        if(active_||!(in.rate>0)||in.rate>1000||!std::isfinite(in.speedFrom)||!std::isfinite(in.speedTo)||!mouse_.restore(in.mouse))return false;
        nudge_=Nudge{};frames_=in.frames;record_=in.record;pending_=in.pending;mouseDelta_=in.mouseDelta;sampled_=in.sampled;mouseMode_=in.mouseMode;reseed_=in.reseed;naming_=in.naming;
        rateFrom_=rateFrames_=displayFrames_=0;pauseStart_=0;rate_=in.rate;speedFrom_=in.speedFrom;speedTo_=in.speedTo;epoch_=SDL_GetTicksNS()-in.elapsed;
        virtualClock_=in.clock;authoredFrames_=in.authoredFrames;sceneFineFrames_=in.sceneFineFrames;fineFrames_=in.fineFrames;gameplayUpdates_=in.gameplayUpdates;
        step_=in.step;stepScene_=in.stepScene;pendingScene_=in.pendingScene;due_=speedTime_=SDL_GetTicksNS();failed_=quit_=false;
        return true;
    }
    void resume_live(){SDL_ResumeAudioStreamDevice(device_);sampled_=false;suppress_=true;mouse_.clear_motion();SDL_ClearAudioStream(device_);}
    bool ready()const{return device_!=nullptr&&!failed_;}
    bool failed()const{return failed_;}
    bool quit()const{return quit_;}
    bool check()const{return check_;}
    uint64_t frames()const{return frames_;}
    bool gpu_effects()const override{return collection.logicHz==120;}
    bool precise_web_geometry()const override{return collection.logicHz==120&&settings::Num("native_precise_web",1)!=0;}
    SceneCadence scene_policy(SceneTimingKind kind)const override{
        if(!collection.sceneHz)return {};
        return activeTiming.cadence(kind);
    }
    bool timing_profile()const{return collection.logicHz==120&&collection.sceneHz!=0;}
    unsigned presentation_rate()const{return collection.presentHz?collection.presentHz:timing_profile()?activeTiming.presentationHz:0;}
    unsigned gameplay_rate()const{return activeTiming.highFramerate?120:activeTiming.rates[0];}
    void scene_clock(SceneCadence cadence)override{pendingScene_=cadence;}
    void simulation_step(SimulationStep step)override{
        bool wasFine=(step_.divisions>1||timing_profile())&&!stepScene_.referenceHz,newFine=(step.divisions>1||timing_profile())&&!pendingScene_.referenceHz;
        auto now=SDL_GetTicksNS();
        if(wasFine&&!newFine)fineActiveNs_+=now-fineWindowStart_;
        if(!wasFine&&newFine)fineWindowStart_=now;
        if(step.divisions!=step_.divisions||pendingScene_.kind!=stepScene_.kind||pendingScene_.referenceHz!=stepScene_.referenceHz){
            due_=now;rate_=pendingScene_.referenceHz?pendingScene_.sample_hz():timing_profile()?gameplay_rate():step.divisions>1?120:24;speedTime_=0;nextFinePresent_=now;
        }
        step_=step;stepScene_=pendingScene_;
    }
    uint64_t script_frame()const{return collection.sceneHz?authoredFrames_:frames_;}
    unsigned virtual_rate()const{return unsigned(std::lround((std::clamp)(rate_,1.0,240.0)));}
    void script_button(uint16_t buttons,unsigned delay=65){script_=buttons;scriptAt_=script_frame()+delay;}
    void schedule_button(unsigned delay,uint16_t buttons){scheduled_[script_frame()+delay]=buttons;}
    void schedule_motion(unsigned delay,double counts){motion_[script_frame()+delay]=counts;}
    void schedule_axis(unsigned delay,int8_t x){axes_[script_frame()+delay]=x;}
    void combat_pattern(unsigned pattern){combatPattern_=pattern;}
    bool begin_frame()override{profiling::begin();profiling::Scope profile(profiling::input_media);
        if(bench_)benchStart_=SDL_GetTicksNS();
        if(active_||quit_)return false;
        if(journal.at_boundary()){if(resumeContinuation)resumeContinuation();journal.finish_replay();}
        if(!journal.replaying()&&!sampled_){if(!events())return false;sampled_=true;stick_frame();}
        std::array<uint32_t,8> input{};for(unsigned i=0;i<4;++i)input[i]=record_.words[i];input[4]=uint32_t(mouseDelta_);input[5]=reseed_;input[6]=mouseMode_;input[7]=sampled_;
        if(!journal.exchange(NativeServiceKind::input,input))return false;
        if(journal.replaying()){for(unsigned i=0;i<4;++i)record_.words[i]=input[i];mouseDelta_=int32_t(input[4]);reseed_=input[5]!=0;mouseMode_=input[6]!=0;sampled_=input[7]!=0;}
        if(!media_.begin_frame())return false;auto reads=stream_.take_reads();pending_.insert(pending_.end(),reads.begin(),reads.end());active_=true;return true;
    }
    void commit_services()override{pending_.clear();media_.commit_frame();active_=false;reseed_=false;}
    void commit_frame()override{
        {profiling::Scope profile(profiling::host_commit);
        commit_services();++frames_;if(!stepScene_.referenceHz)++gameplayUpdates_;if(step_.divisions>1){if(stepScene_.referenceHz)++sceneFineFrames_;else ++fineFrames_;}
        if(collection.sceneHz){if(step_.legacy_boundary())++authoredFrames_;virtualClock_.advance(virtual_rate());}
        sampled_=false;
        auto blocks=audio_.take_audio();std::vector<int16_t> pcm;pcm.reserve(blocks.size()*128);
        for(auto& block:blocks)for(auto word:block){pcm.push_back(int16_t(word>>16));pcm.push_back(int16_t(word));}
        if(journal.replaying())return;
        // The mixer follows the wall clock, so after a freeze (a hitch, a slow disc read) it makes up every missed block
        // at once: queued whole, that sound would play late by the freeze's length for the rest of the session (a
        // player's report, 2026-12-05). Normally 35-60 ms are queued; past 100 ms the oldest new audio (the frozen
        // moment) is dropped down to 40 ms; level-start hitches (music decode, 30-60 ms) would add up otherwise.
        // 32 kHz stereo s16 = 64 samples per ms.
        size_t skip=0;
        if((!check_||timed_)&&!pcm.empty()&&!std::getenv("T3K_AUDIO_NO_TRIM")){
            size_t queued=size_t((std::max)(0,SDL_GetAudioStreamQueued(device_)))/2,total=queued+pcm.size();
            if(total>100*64)skip=(std::min)(pcm.size(),(total-40*64)&~size_t(1));
            if(skip&&std::getenv("T3K_AUDIO_LOG"))std::printf("audio: frame %llu, %.1f ms behind, %.1f ms dropped\n",frames_,total/64.0,skip/64.0);
        }
        if((!check_||timed_)&&pcm.size()>skip)audio_pace::Put(pcm.data()+skip,pcm.size()-skip);
        audio_pace::Tick();
        // Test switches: T3K_TEST_STALL=<frame>:<ms> freezes once (as a hitch would), T3K_AUDIO_LOG=1 prints the queued audio.
        {static const char* stall=std::getenv("T3K_TEST_STALL");
            if(stall&&frames_==std::strtoull(stall,nullptr,10))if(const char* ms=std::strchr(stall,':'))SDL_Delay(uint32_t(std::atoi(ms+1)));
            static const bool log=std::getenv("T3K_AUDIO_LOG")!=nullptr;
            if(log&&frames_%60==0)std::printf("audio: frame %llu, %.1f ms queued\n",frames_,SDL_GetAudioStreamQueued(device_)/128.0);}
        for(auto it=collection.screenshots.begin();it!=collection.screenshots.end();){
            if(it->first==frames_){auto* picture=SDL_RenderReadPixels(renderer_,nullptr);if(picture){SDL_SaveBMP(picture,it->second.c_str());SDL_DestroySurface(picture);}it=collection.screenshots.erase(it);}else ++it;
        }
        if(presentThisFrame_){profiling::Scope profile(profiling::present);draw_overlay();if(!SDL_RenderPresent(renderer_))failed_=quit_=true;
            fake_vsync();lastPresent_=SDL_GetTicksNS();
            if(step_.divisions>1){if(!stepScene_.referenceHz)++finePresents_;
                if(auto hz=presentation_rate()){nextFinePresent_+=1000000000ULL/hz;   // never a backlog of pictures to catch up
                    if(nextFinePresent_<lastPresent_)nextFinePresent_=lastPresent_;}}}
        if(bench_){auto now=SDL_GetTicksNS();std::fprintf(bench_,"%llu,%u,%u,%.6f,%.6f,%u,%.2f,%d\n",frames_,step_.divisions,step_.index,double(now-(benchLast_?benchLast_:benchStart_))/1000000.,double(now-benchStart_)/1000000.,unsigned(stepScene_.referenceHz),rate_,int(presentThisFrame_));benchLast_=now;}
        if(profile_&&profiling::fence()&&presentThisFrame_){profiling::Scope profile(profiling::gpu_drain);if(!SDL_WaitForGPUIdle(SDL_GetGPURendererDevice(renderer_)))failed_=quit_=true;}
        if(!check_||timed_){uint64_t interval=uint64_t(1000000000.0/rate_);due_+=interval;auto now=SDL_GetTicksNS();if(step_.divisions==1&&due_<now)due_=now;}
        }
        if(profile_){auto now=SDL_GetTicksNS();profiling::emit(profile_,frames_,step_.divisions,step_.index,double(now-(profileLast_?profileLast_:now))/1000000.);profileLast_=now;}
    }
    void abort_frame()override{media_.abort_frame();active_=false;}
    bool poll_inputs(NativeFrameMemory& memory)override{profiling::Scope profile(profiling::input_media);
        mem_=&memory;
        for(const auto& read:pending_)if(!media_.accept(read))return false;
        unsigned completed;if(!media_.deliver(memory,stream_,2048,completed))return false;
        if(reseed_){uint32_t position=uint32_t(int32_t(int8_t(record_.words[2]>>8)))&~1U;
            if(!memory.write32(0x806B9948,position)||!memory.write32(0x801133B4,0)||!memory.write32(0x801133B8,64)||!memory.write32(0x801133D8,0)||!memory.write32(0x806B992C,0))return false;}
        if(mouseMode_&&!memory.write32(0x801133B4,uint32_t(mouseDelta_)))return false;
        if(!write_session_byte(memory,0x8010BEF0,mouseMode_?32:0))return false;
        NativeControllers controllers(memory,{});return controllers.publish(1,record_);
    }
    bool video_sync(int32_t request,uint32_t& field)override{
        uint64_t ticks=frames_*5-fineFrames_*4;
        std::array<uint32_t,8> event{uint32_t(request),check_?uint32_t(collection.sceneHz?virtualClock_.events(60):ticks*60/120):uint32_t((SDL_GetTicksNS()-epoch_)*60/1000000000ULL)};
        if(!journal.exchange(NativeServiceKind::video,event)||event[0]!=uint32_t(request))return false;field=event[1];return request==-1;
    }
    bool audio_target(uint64_t current,uint64_t& target)override{
        target=check_&&!timed_?(collection.sceneHz?virtualClock_.next_events(virtual_rate(),500):(frames_*5-fineFrames_*4+(step_.divisions>1?1:5))*500/120):(SDL_GetTicksNS()-epoch_)*500/1000000000ULL+16;target=(std::max)(current,target);
        std::array<uint32_t,8> event{uint32_t(current),uint32_t(current>>32),uint32_t(target),uint32_t(target>>32)};
        if(!journal.exchange(NativeServiceKind::audio,event)||(uint64_t(event[0])|(uint64_t(event[1])<<32))!=current)return false;
        target=uint64_t(event[2])|(uint64_t(event[3])<<32);return true;
    }
    bool detect(CommandMemory& memory,uint32_t port)override{
        // This frontend exposes one sampled logical controller, backed by the
        // selected pad/keyboard or mouse path. Other ports are disconnected.
        NativeControllers controllers(memory,{});return controllers.publish(port,port==1?record_:NativeControllerPort{});
    }
    bool submit_picture(NativeFrameRenderer& pipeline,SDL_Renderer* renderer,t3knative::Picture picture,uint64_t serial,const SDL_FRect&,std::string& error)override{profiling::Scope profile(profiling::render_submit);
        if(journal.replaying())return pipeline.accept_without_draw(std::move(picture),serial,error);
        presentThisFrame_=step_.divisions==1||!presentation_rate()||SDL_GetTicksNS()>=nextFinePresent_;
        bool screenshot=false;for(const auto& shot:collection.screenshots)screenshot|=shot.first==frames_+1;if(screenshot)presentThisFrame_=true;
        // Feedback is a property of the drawing operation order, not the
        // scene label. This also covers course/death/menu particles when
        // they use the same supported leading feedback composition.
        bool effectPicture=t3knative::SupportsTimeIntegratedFeedback(picture);
        auto feedback=!effectPicture||std::getenv("T3K_PINNED_TRANSITION_FEEDBACK")?t3knative::FeedbackSampling::pinned:std::getenv("T3K_CONTINUOUS_TRANSITION_FEEDBACK")?t3knative::FeedbackSampling::continuous:std::getenv("T3K_CLOCKED_TRANSITION_FEEDBACK")?t3knative::FeedbackSampling::clocked:t3knative::FeedbackSampling::timeIntegrated;
        bool late=(!check_||timed_)&&SDL_GetTicksNS()>due_+8333333;
        if(feedback==t3knative::FeedbackSampling::pinned&&step_.divisions>1&&!step_.legacy_boundary()&&(!presentThisFrame_||(late&&!screenshot))){presentThisFrame_=false;return pipeline.accept_without_draw(std::move(picture),serial,error);}
        // Every other picture (time-integrated effects: menus, level entry / travel / clear, death...) is still drawn
        // - its feedback needs every step - but not PRESENTED while the simulation is behind: a present waits for the
        // display's refresh, so on a 60 / 90 Hz screen presenting every 120 Hz step slowed those scenes to the
        // display's rate (half speed at 60 Hz; tools/t3k_pacing.py, 2026-11-27). At most 50 ms without a picture.
        if(presentThisFrame_&&late&&!screenshot&&step_.divisions>1&&SDL_GetTicksNS()-lastPresent_<50000000ULL)presentThisFrame_=false;
        int outW=0,outH=0;SDL_GetRenderOutputSize(renderer,&outW,&outH);
        if(outW<=0||outH<=0){error="Invalid render output size";return false;}
        bool original=settings::Num("native_view",1)==0;
        int cap=int(settings::Num("resolution",0)),height=cap>0?(std::min)(cap,outH):outH;
        int width=(std::max)(1,int(double(outW)*height/outH));
        if(original){width=360;height=240;}
        float aspect=original?4.f/3:native_aspect_ratio(float(outW),float(outH));
        if(step_.divisions>1&&step_.index&&scene_){width=sceneWidth_;height=sceneHeight_;original=presentationOutput_;aspect=sceneAspect_;}
        sceneAspect_=aspect;
        if(!scene_||sceneWidth_!=width||sceneHeight_!=height){
            if(scene_)SDL_DestroyTexture(scene_);
            scene_=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_TARGET,width,height);
            sceneWidth_=width;sceneHeight_=height;
            if(!scene_){error=SDL_GetError();return false;}
            SDL_SetTextureBlendMode(scene_,SDL_BLENDMODE_NONE);SDL_SetTextureScaleMode(scene_,SDL_SCALEMODE_LINEAR);
        }
        t3knative::SetLineStyle(!original&&settings::Num("sharp_vectors",1)!=0,float(settings::Num("sharp_core",0.35)),float(settings::Num("sharp_glow",0.4)),float(settings::Num("sharp_max_size",100)));
        SDL_SetRenderTarget(renderer,scene_);SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);
        SDL_FRect wide=original?SDL_FRect{0,0,float(width),float(height)}:native_aspect_fit(float(width),float(height),aspect);
        float h=(std::min)(wide.h,wide.w*0.75f),w=h*4/3;
        SDL_FRect dst{wide.x+(wide.w-w)/2,wide.y+(wide.h-h)/2,w,h};
        bool expanded=!original&&wide.w>w+1;
        if(collection.sceneHz&&expanded&&settings::Num("native_wide_hud",1)!=0&&native_hud_layout_scene(stepScene_.kind))
            apply_native_hud_layout(picture,(wide.w-w)*180.f/w);
        pipeline.set_camera(camera_.update(picture,stepScene_.kind,dst,expanded?wide:dst,!original));
        pipeline.set_view(expanded?&wide:nullptr);

        bool ok=step_.divisions>1?pipeline.submit_simulation_picture(renderer,std::move(picture),serial,dst,step_.index,step_.divisions,error,step_.numerator,feedback):pipeline.submit_picture(renderer,std::move(picture),serial,dst,error);
        if(ok)timingTrace_.display(frames_,renderer,step_,stepScene_);
        SDL_SetRenderTarget(renderer,nullptr);
        if(!ok)return false;
        if(step_.divisions>1&&!stepScene_.referenceHz)++fineDraws_;
        presentationOutput_=original;
        if(!presentThisFrame_)return true;
        SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);crt::LoadSettings();if(profile_&&crt::Mode()!=0){error="Profiling requires CRT disabled";return false;}
        SDL_FRect output=native_aspect_fit(float(outW),float(outH),original?4.f/3:float(sceneWidth_)/sceneHeight_);
        crt::DrawPicture(renderer,scene_,output,360,240);return true;
    }
    void published_picture(const t3knative::Picture& picture,NativeFrameMemory& memory,bool gameplay)override{
        // Test: T3K_HASH_EVERY=N prints a RAM checksum every N pictures (check runs; save-state continuity).
        if(check_&&!journal.replaying()){static const unsigned every=[]{auto* v=std::getenv("T3K_HASH_EVERY");return v?unsigned(std::strtoul(v,nullptr,10)):0u;}();
            if(every&&frames_%every==0){uint64_t h=14695981039346656037ULL;for(unsigned i=0;i<4;++i)for(auto b:memory.bank(NativeFrameMemory::Bank(i))){h^=b;h*=1099511628211ULL;}
                std::printf("HASH %llu %016llX step %u/%u fine %llu\n",(unsigned long long)frames_,(unsigned long long)h,step_.index,step_.divisions,(unsigned long long)fineFrames_);}
            // T3K_DUMP_AT=N:prefix writes the four RAM banks at picture N (the last time it is published wins)
            static const auto dumpAt=[]{auto* v=std::getenv("T3K_DUMP_AT");return v?std::string(v):std::string();}();
            if(!dumpAt.empty()&&frames_==std::strtoull(dumpAt.c_str(),nullptr,10)){auto prefix=dumpAt.substr(dumpAt.find(':')+1);
                for(unsigned i=0;i<4;++i){auto bank=memory.bank(NativeFrameMemory::Bank(i));if(FILE* f=std::fopen((prefix+std::to_string(i)+".bin").c_str(),"wb")){std::fwrite(bank.data(),1,bank.size(),f);std::fclose(f);}}}}
        if(profiling::enabled()){auto& p=profiling::data;p.segments=unsigned(picture.segs.size());p.blobs=unsigned(picture.blobs.size());p.glyphs=unsigned(picture.glyphs.size());p.ops=unsigned(picture.ops.size());auto bank=memory.bank(NativeFrameMemory::system);auto* lives=bank.data()+0xBAC7C;profiling::lives=uint32_t(lives[0])<<24|uint32_t(lives[1])<<16|uint32_t(lives[2])<<8|lives[3];}
        if(!journal.replaying()){
            auto trace=stepScene_;if(timing_profile()&&!trace.referenceHz){trace=activeTiming.cadence(SceneTimingKind::none,true);}
            timingTrace_.picture(frames_,gameplay,picture,memory,step_,trace);
        }
        bool zoom=false,web=false;for(const auto& op:picture.ops){zoom|=op.kind==t3knative::Op::kZoom;web|=op.kind==t3knative::Op::kWeb;}
        uint32_t position=0,flags=0,slotPosition=0;
        bool claw=false;
        if(web&&memory.read32(0x800DC100,position)){
            for(uint32_t at=0x8003C000;at<0x80040000;at+=4){
                if(memory.read32(at+12,flags)&&flags==0x80000401&&memory.read32(at,slotPosition)&&slotPosition==position){claw=true;break;}
            }
        }
        inPlay_=web&&claw;
        auto clamp=[](double value){return (std::clamp)(value,15.0,60.0);};
        double play=clamp(settings::Num("game_speed",20)),warp=settings::Num("warp_speed",60),menus=settings::Num("menu_speed",30);
        double target=stepScene_.referenceHz?stepScene_.sample_hz():timing_profile()?gameplay_rate():step_.divisions>1?120:zoom&&!web?(warp>0?clamp(warp):play):web&&claw?play:menus>0?clamp(menus):play;
        auto now=SDL_GetTicksNS();
        if(!speedTime_){rate_=target;speedFrom_=target;speedTo_=target;}
        if(target!=speedTo_){speedFrom_=rate_;speedTo_=target;}
        double seconds=(std::clamp)(settings::Num("warp_ramp",0.5),0.0,2.0);
        double step=timing_profile()?240:step_.divisions>1?120:seconds>0?(std::max)(std::abs(speedTo_-speedFrom_),1.0)*(now-speedTime_)*1e-9/seconds:60;
        if(rate_<speedTo_)rate_=(std::min)(speedTo_,rate_+step);else rate_=(std::max)(speedTo_,rate_-step);
        speedTime_=now;
        // Invulnerability = the game's own CHUPACABRA password cheat: flag 32 of $801133A8, which each level start turns
        // into $800BA358 = 0 (else 0x121; TempestSession.h). Kept set while on (a loaded state may lack it), cleared
        // once when switched off (a typed password still works with the setting off); in play $800BA358 follows at once.
        if(!journal.replaying()){bool want=settings::Num("cheat_invulnerable",0)!=0;
            if(want||invulnerable_){uint32_t flags,armed;
                if(memory.read32(0x801133A8,flags)&&bool(flags&32)!=want)memory.write32(0x801133A8,want?flags|32:flags&~32U);
                if(web&&memory.read32(0x800BA358,armed)&&(want?armed==0x121:armed==0))memory.write32(0x800BA358,want?0:0x121);}
            invulnerable_=want;}
        if(!journal.replaying()&&web&&settings::Num("cheat_inf_lives",0)!=0){uint32_t lives;if(memory.read32(0x800BAC7C,lives)&&(lives==1||lives==2))memory.write32(0x800BAC7C,3);}
        // Scores are the only inherited helper that writes through a RAM view.
        // Protect both writable regions with the native phase journal first.
        std::vector<uint32_t> scores;std::array<uint32_t,8> event{};memory.read32(0x800BAC7C,event[0]);
        if(!journal.replaying()){
            memory.edit_words(NativeFrameMemory::system,0x113420,32,[](auto){});
            memory.edit_words(NativeFrameMemory::system,0x10C3A0,0x1A0,[&](auto){auto bank=memory.bank(NativeFrameMemory::system);t3kscores::AfterField(const_cast<uint8_t*>(bank.data()),bank.size());});
            uint32_t v;for(uint32_t at=0x80113420;at<0x80113440;at+=4){memory.read32(at,v);scores.push_back(v);}
            for(uint32_t at=0x8010C3A0;at<0x8010C540;at+=4){memory.read32(at,v);scores.push_back(v);}
        }
        if(!journal.exchange(NativeServiceKind::scores,event,&scores)||scores.size()!=112){failed_=quit_=true;return;}
        if(journal.replaying()){
            memory.write32(0x800BAC7C,event[0]);
            unsigned i=0;for(uint32_t at=0x80113420;at<0x80113440;at+=4)memory.write32(at,scores[i++]);
            for(uint32_t at=0x8010C3A0;at<0x8010C540;at+=4)memory.write32(at,scores[i++]);
        }
    }
    void name_entry(bool active)override{naming_=active;if(active&&check_)std::printf("Native original name entry at frame %llu\n",frames_);}
private:
    // Nudge assist (owner 2026-11-27: small nudges sometimes moved two lanes). The game moves the claw by
    // axis * 768/65536 lanes a tick (spread over the fine steps) and never settles it on a lane, so an
    // 80-100 ms flick at full push covers ~2 lanes. Here a push from neutral = exactly one lane, driven at
    // top speed to just past the lane's whole number (the game's lane = floor(position)); held for
    // t3k_nudge_hold seconds it becomes the plain stick (sweep: same speed / curve / sensitivity); release
    // after a sweep stops where it is. Taps during a nudge add a lane. Runs once per frame, before the
    // journal records the input, so save-state replays see the filtered axis.
    // Tests: T3K_NUDGE_SCRIPT=start,period,len,axis (check runs: a flick of len frames every period, four
    // right then four left), T3K_CLAW_LOG=1 (per frame: raw / sent axis, claw position).
    NativeFrameMemory* mem_=nullptr;bool inPlay_=false;uint64_t playFrames_=0;
    struct Nudge{bool active=false,sweeping=false;int dir=0,lastSign=0;double cmd=0,target=0,held=0;std::array<int,4> recent{};unsigned at=0;};
    Nudge nudge_;
    // Mouse with the pad (2026-11-29, owner: Steam Input maps the Deck / Steam Controller LEFT trackpad to the
    // mouse - its circular wheel haptics stay - and wants the pad's stick and buttons at the same time; the "Mouse /
    // trackball" controller drops them). In pad mode (t3k_pad_mouse 1) relative mouse X becomes lanes
    // (kMouseLanesPerCount, the measured rate of the game's own mouse mode, x Sensitivity), sent on the left-stick
    // axis at the game's exact rate (axis x 768/65536 lanes a tick, see the nudge above) with the remainder carried
    // (cap 3 lanes); a frame with mouse movement in flight overrides the stick and the nudge. Mouse buttons as in
    // mouse mode (left fire, right Nuon, middle zapper; added in events()). The game's spinner device is not used:
    // it cannot be ORed with the pad's analog record.
    // Test: T3K_MOUSE_SCRIPT=start,counts,frames[,period] (check runs, either mode: counts a play frame for frames
    // frames, repeated every period frames, alternating direction), with T3K_CLAW_LOG=1.
    static constexpr double kMouseLanesPerCount=1.0/64; // measured: exact; not yet compared with mouse mode's rate
    double padMouse_=0,mousePending_=0;
    double scripted_mouse()const{
        static const char* script=std::getenv("T3K_MOUSE_SCRIPT");
        if(!check_||!script||!inPlay_)return 0;
        unsigned start=0,frames=0,period=0;double counts=0;
        if(std::sscanf(script,"%u,%lf,%u,%u",&start,&counts,&frames,&period)<3||playFrames_<start)return 0;
        uint64_t k=playFrames_-start,r=period?k/period:0;if(period)k%=period;
        return k<frames?(r%2?-counts:counts):0;
    }
    bool mouse_frame(int& out){
        double counts=padMouse_;padMouse_=0;
        if(settings::Num("t3k_pad_mouse",1)==0){mousePending_=0;return false;}
        if(counts==0&&mousePending_==0)return false;
        mousePending_=(std::clamp)(mousePending_+counts*kMouseLanesPerCount,-3.0,3.0);
        double perUnit=768.0/65536*(step_.divisions?step_.fraction():1.0),units=mousePending_/perUnit;
        out=0;if(std::abs(units)>=20){out=int((std::clamp)(std::lround(units),-90L,90L));mousePending_-=out*perUnit;} // 20 = the game's deadzone
        if(counts==0&&out==0){mousePending_=0;return false;} // a leftover under the deadzone: let it go, the stick is back
        record_.words[1]=(record_.words[1]&~0xFF00U)|(uint32_t(uint8_t(int8_t(out)))<<8);
        return true;
    }
    void stick_frame(){
        if(!mem_)return;
        if(!inPlay_){nudge_=Nudge{};padMouse_=mousePending_=0;return;}
        ++playFrames_;
        static const char* script=std::getenv("T3K_NUDGE_SCRIPT");
        if(check_&&script){unsigned start=0,period=0,len=0;int axis=0;
            if(std::sscanf(script,"%u,%u,%u,%d",&start,&period,&len,&axis)==4&&period&&playFrames_>=start){
                uint64_t k=(playFrames_-start)%period,n=(playFrames_-start)/period;int sign=(n/4)%2?-1:1;
                int8_t value=k<len?int8_t(sign*axis):0;record_.words[1]=(0x4000u<<16)|(uint32_t(uint8_t(value))<<8);}
        }
        int raw=int8_t(record_.words[1]>>8),out=raw;
        uint32_t position=0;bool known=mem_->read32(0x800DC100,position);
        if(!mouseMode_&&known&&settings::Num("t3k_nudge",1)!=0){
            auto& n=nudge_;
            double perUnit=768.0/65536*(step_.divisions?step_.fraction():1.0),dt=1.0/(std::max)(rate_,1.0);
            int top=(std::clamp)(shape_stick_axis(32767,settings::Num("t3k_stick_curve",2.5),settings::Num("t3k_input_gain",0.9))/256,40,90);
            bool quiet=true;for(int v:n.recent)quiet&=v==0;
            if(quiet&&!n.active)n.cmd=int32_t(position)/65536.0; // nothing in flight: the game's own position
            int sign=raw>19?1:raw<-19?-1:0;
            if(sign&&sign!=n.lastSign){
                if(n.active&&sign==n.dir)n.target+=sign;
                else{n.dir=sign;n.target=sign>0?std::ceil(n.cmd+0.25):std::floor(n.cmd-0.25);n.active=true;}
                n.sweeping=false;n.held=0;
            }
            if(sign){n.held+=dt;if(!n.sweeping&&sign==n.dir&&n.held>=(std::clamp)(settings::Num("t3k_nudge_hold",0.08),0.0,1.0)){n.sweeping=true;n.active=false;}}
            else if(n.sweeping)n.sweeping=false;
            n.lastSign=sign;
            if(n.sweeping)out=raw;
            else if(n.active){
                double units=(n.target+0.03-n.cmd)/perUnit; // aim just past the whole number: floor() = the lane
                if(std::abs(units)<10){out=0;n.active=false;}
                else{out=int(std::lround(units));if(std::abs(out)<20)out=out<0?-20:20;out=(std::clamp)(out,-top,top);}
            }else out=0; // the nudge is done: wait on its lane until the hold turns it into a sweep
            n.cmd+=out*perUnit;n.recent[n.at++%n.recent.size()]=out;
            record_.words[1]=(record_.words[1]&~0xFF00U)|(uint32_t(uint8_t(int8_t(out)))<<8);
        }
        if(!mouseMode_&&mouse_frame(out))nudge_=Nudge{};
        static bool log=std::getenv("T3K_CLAW_LOG")!=nullptr;
        if(log)std::printf("claw f%llu p%llu step%u/%u raw %d sent %d pos %.4f cmd %.4f rate %.1f held %.3f\n",frames_,playFrames_,step_.index,step_.divisions,raw,out,int32_t(position)/65536.0,nudge_.cmd,rate_,nudge_.held);
    }
    std::FILE* profile_=nullptr;uint64_t profileLast_=0;
    std::FILE* bench_=nullptr;uint64_t benchStart_=0,benchLast_=0;
    bool events(){
        if(check_&&bench_){if(const char* limit=std::getenv("T3K_BENCH_FRAMES"))if(frames_>=std::strtoull(limit,nullptr,10)){quit_=true;return false;}}
        if(check_&&collection.fineCheckLimit&&gameplayUpdates_>=collection.fineCheckLimit){quit_=true;std::printf("Native bounded soak: %llu gameplay updates, %llu fine steps, %llu total pictures, %llu audio blocks.\n",gameplayUpdates_,fineFrames_,frames_,audio_.completed_blocks());if(collection.sceneHz)std::printf("Scene timing: %llu fine scene samples, %llu authored frames, %llu virtual clock units\n",sceneFineFrames_,authoredFrames_,virtualClock_.ticks());return false;}
        if(collection.restartAt&&frames_==*collection.restartAt){collection.restartAt.reset();std::fprintf(stderr,"Native restart at frame %llu\n",frames_);throw NativeRestart{};}
        for(auto it=collection.stateTests.begin();it!=collection.stateTests.end();){
            if(it->first==frames_){int action=it->second;it=collection.stateTests.erase(it);if(stateAction)stateAction(action);}
            else ++it;
        }
        if(timed_&&(collection.logicHz==120?gameplayUpdates_>=(timing_profile()&&!activeTiming.highFramerate?10*gameplay_rate():1200):frames_>=700)){
            quit_=true;uint64_t elapsed=fineActiveNs_+((step_.divisions>1||timing_profile())&&!stepScene_.referenceHz?SDL_GetTicksNS()-fineWindowStart_:0);
            std::printf("Live clock/audio check: %llu frames, %llu fine steps, %.3f active seconds, %.2f simulation Hz, %llu fine displays, %llu fine history draws, %llu audio blocks, %d bytes queued.\n",frames_,fineFrames_,elapsed*1e-9,elapsed?gameplayUpdates_*1e9/elapsed:0,finePresents_,fineDraws_,audio_.completed_blocks(),SDL_GetAudioStreamQueued(device_));return false;
        }
        for(;;){
            SDL_Event event;while(SDL_PollEvent(&event)){
                pads::HandleEvent(event);
                if(event.type==SDL_EVENT_KEY_DOWN&&!event.key.repeat){if(event.key.scancode==SDL_SCANCODE_F11)toggle_fullscreen();if(event.key.scancode==SDL_SCANCODE_F5)settings::Reload();
                    if(event.key.scancode==SDL_SCANCODE_F4)settings::Save("show_rates",settings::Num("show_rates",0)==0?"1":"0");
                    if(event.key.scancode==SDL_SCANCODE_F7)settings::Save("native_view",settings::Num("native_view",1)==0?"1":"0");}
                if(event.type==SDL_EVENT_QUIT)quit_=true;
                if(event.type==SDL_EVENT_KEY_DOWN&&!event.key.repeat&&event.key.scancode==SDL_SCANCODE_ESCAPE){if(menu::IsOpen())menu::Close();else menu::Open();}
                if(event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN&&(event.gbutton.button==SDL_GAMEPAD_BUTTON_GUIDE||event.gbutton.button==SDL_GAMEPAD_BUTTON_BACK)){if(menu::IsOpen())menu::Close();else menu::Open();}
                if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST&&!check_&&!collection.menuTest)menu::Open();
                if(event.type==SDL_EVENT_WINDOW_FOCUS_GAINED)SDL_HideCursor();   // no mouse use: keep it out of view
                if(event.type==SDL_EVENT_WINDOW_FOCUS_LOST)SDL_ShowCursor();
            }
            if(collection.menuTest&&!menuTestOpened_&&frames_>=30){menuTestOpened_=true;menu::Open(collection.menuTest==2);}
            pad_=pads::Current();
            if(quit_)return false;
            if(menu::IsOpen()){
                auto start=SDL_GetTicksNS();pauseStart_=start;SDL_SetWindowRelativeMouseMode(window_,false);SDL_PauseAudioStreamDevice(device_);
                bool waitRelease=true;menu::Update({},SDL_GetTicksNS());
                while(menu::IsOpen()&&!quit_){
                    while(SDL_PollEvent(&event)){pads::HandleEvent(event);if(event.type==SDL_EVENT_QUIT)quit_=true;
                        if(event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN&&event.gbutton.button==SDL_GAMEPAD_BUTTON_GUIDE)menu::Close();
                        if(event.type==SDL_EVENT_KEY_DOWN&&!event.key.repeat&&event.key.scancode==SDL_SCANCODE_F11)toggle_fullscreen();
                    }pad_=pads::Current();
                    auto nav=menu::ReadNav(pad_,SDL_GetKeyboardState(nullptr));
                    if(waitRelease){bool held=nav.up||nav.down||nav.left||nav.right||nav.ok||nav.back||nav.cancel||nav.reset||controls::Held(pad_)!=0;nav={};waitRelease=held;}
                    uint32_t held=controls::Held(pad_),pressed=waitRelease?0:held&~bindHeld_;bindHeld_=held;
                    for(int i=0;i<controls::kButtonCount;++i)if(pressed&(1U<<i)){nav.new_button=i;break;}
                    int action=menu::Update(nav,SDL_GetTicksNS());
                    if(action==menu::kToggleFullscreen)toggle_fullscreen();
                    if((action==menu::kSaveState||action==menu::kLoadState)&&stateAction)stateAction(action);
                    if(action==t3k_menu::kRestart)throw NativeRestart{};
                    if(action==menu::kQuit)quit_=true;
                    int w,h;SDL_GetRenderOutputSize(renderer_,&w,&h);menu::Draw(renderer_,w,h);
                    // --menu tests: --winshot=N counts the menu's presents, then quits
                    if(collection.menuTest){++menuPresents_;for(auto it=collection.screenshots.begin();it!=collection.screenshots.end();){
                        if(it->first==menuPresents_){auto* picture=SDL_RenderReadPixels(renderer_,nullptr);if(picture){SDL_SaveBMP(picture,it->second.c_str());SDL_DestroySurface(picture);}it=collection.screenshots.erase(it);if(collection.screenshots.empty())quit_=true;}else ++it;}}
                    SDL_RenderPresent(renderer_);SDL_Delay(8);
                }
                auto paused=SDL_GetTicksNS()-start;pauseStart_=0;epoch_+=paused;due_+=paused;nextFinePresent_+=paused;if(step_.divisions>1)fineWindowStart_+=paused;SDL_ResumeAudioStreamDevice(device_);suppress_=true;mouse_.clear_motion();reseed_=true;
                if(quit_)return false;
            }
            if((check_&&!timed_)||SDL_GetTicksNS()>=due_)break;
            SDL_Delay(1);
        }
        if(!check_)t3k_menu::Hotkeys(controls::Held(pad_),SDL_GetTicksNS());
        bool mouse=settings::Str("controller","auto")=="mouse";
        if(mouse!=mouseMode_){mouseMode_=mouse;suppress_=true;mouse_.clear_motion();reseed_=true;}
        double padMouse=mouseMode_?0:(std::clamp)(settings::Num("t3k_pad_mouse",1),0.0,5.0);
        SDL_SetWindowRelativeMouseMode(window_,(mouseMode_||padMouse>0)&&!check_);
        // "Spinner direction" (2026-12-08, a player: the spinner turned the claw the wrong way): real mouse only.
        const double mouseSign=settings::Num("t3k_mouse_reverse",0)!=0?-1:1;
        if(mouseMode_){uint8_t previous=uint8_t(record_.words[2]>>8)&0xFE;if(!sample_sdl_mouse(mouse_,!check_,record_,settings::Num("t3k_input_gain",0.9),mouseSign))return false;
            // Relative host motion already has an unambiguous direction. Seed
            // the hardware decoder's direction latch to avoid its zero-history
            // wrap quirk; gameplay still uses its original sensitivity/clamp.
            mouseDelta_=native_relative_direction(previous,uint8_t(record_.words[2]>>8));
            if(check_){if(auto it=motion_.find(script_frame());it!=motion_.end()&&(!collection.sceneHz||step_.index==0))mouse_.add_motion(it->second);if(combatPattern_&&step_.divisions>1)mouse_.add_motion(fineFrames_%1800<900?2:-2);mouse_.add_motion(scripted_mouse());record_=mouse_.sample({true});mouseDelta_=native_relative_direction(previous,uint8_t(record_.words[2]>>8));}
            uint32_t buttons=record_.words[1]>>16;
            // Keyboard: the keys bound in the menu (controls::; the function keys come with Held below).
            if(controls::DirHeld(controls::kUp))buttons|=0x200;if(controls::DirHeld(controls::kDown))buttons|=0x800;
            if(controls::DirHeld(controls::kLeft))buttons|=0x400;if(controls::DirHeld(controls::kRight))buttons|=0x100;
            buttons|=t3k_menu::NuonButtons(controls::Held(nullptr));
            // The pad's buttons as bound in the menu, and its d-pad, with the mouse (2026-12-03, owner: in mouse
            // mode only Back worked). Same bits as pad mode; the claw stays on the mouse (the stick is not used).
            if(pad_){buttons|=t3k_menu::NuonButtons(controls::Held(pad_));
                if(SDL_GetGamepadButton(pad_,SDL_GAMEPAD_BUTTON_DPAD_UP))buttons|=0x200;if(SDL_GetGamepadButton(pad_,SDL_GAMEPAD_BUTTON_DPAD_DOWN))buttons|=0x800;
                if(SDL_GetGamepadButton(pad_,SDL_GAMEPAD_BUTTON_DPAD_LEFT))buttons|=0x400;if(SDL_GetGamepadButton(pad_,SDL_GAMEPAD_BUTTON_DPAD_RIGHT))buttons|=0x100;}
            record_.words[1]=(record_.words[1]&65535)|(buttons<<16);
        }else {
            // Preserve native signed analog axes and keyboard / d-pad (Back opens the collection menu; the Nuon
            // button is a bindable one, LB by default). The collection remaps only its eleven bindable buttons.
            // Keyboard: movement keys as the d-pad; the function keys come with controls::Held below (bound in the menu).
            NativePadSample keyMove{};keyMove.connected=true;
            if(controls::DirHeld(controls::kUp))keyMove.held|=pad_button(PadButton::up);
            if(controls::DirHeld(controls::kDown))keyMove.held|=pad_button(PadButton::down);
            if(controls::DirHeld(controls::kLeft))keyMove.held|=pad_button(PadButton::left);
            if(controls::DirHeld(controls::kRight))keyMove.held|=pad_button(PadButton::right);
            auto keyboard=native_pad_record(keyMove);
            auto input=sample_sdl_pad(pad_);input.held&=pad_button(PadButton::up)|pad_button(PadButton::down)|pad_button(PadButton::left)|pad_button(PadButton::right);
            input.leftX=shape_stick_axis(input.leftX,settings::Num("t3k_stick_curve",2.5),settings::Num("t3k_input_gain",0.9));
            input.leftY=shape_stick_axis(input.leftY,settings::Num("t3k_stick_curve",2.5),settings::Num("t3k_input_gain",0.9));
            input.connected=true;record_=native_pad_record(input);
            record_.words[1]|=keyboard.words[1]|uint32_t(t3k_menu::NuonButtons(controls::Held(pad_)))<<16;
            float mx=0,my=0;SDL_MouseButtonFlags mb=SDL_GetRelativeMouseState(&mx,&my); // drained every frame
            if(padMouse>0&&!check_){padMouse_+=double(mx)*padMouse*mouseSign;
                record_.words[1]|=uint32_t((mb&SDL_BUTTON_LMASK?0x4000:0)|(mb&SDL_BUTTON_RMASK?0x1000:0)|(mb&SDL_BUTTON_MMASK?8:0))<<16;}
            if(check_)padMouse_+=scripted_mouse()*padMouse;
        }
        if(check_&&combatPattern_&&(step_.divisions>1||timing_profile())&&!stepScene_.referenceHz){
            uint64_t tick=timing_profile()&&!activeTiming.highFramerate?gameplayUpdates_:fineFrames_/5;unsigned pattern=*combatPattern_;
            uint16_t buttons=uint16_t((pattern==1?0:0x4000)|(pattern==2||mouseMode_?0:(tick%180<90?0x100:0x400))|(tick%120<45?(mouseMode_?0x1000:0x10):0)|(pattern==3&&fineFrames_%1200==0?8:0));
            if(pattern==4){buttons=uint16_t(0x4000|(tick%120<60?(mouseMode_?0x1000:0x10):0));if(!mouseMode_)record_.words[1]=(record_.words[1]&~0xFF00U)|(uint32_t(uint8_t(tick%360<180?80:-80))<<8);}
            record_.words[1]|=uint32_t(buttons)<<16;
        }
        if(script_frame()==scriptAt_)record_.words[1]|=uint32_t(script_)<<16;
        if(auto it=scheduled_.find(script_frame());it!=scheduled_.end())record_.words[1]|=uint32_t(it->second)<<16;
        if(auto it=axes_.find(script_frame());it!=axes_.end())record_.words[1]=(record_.words[1]&~0xFF00U)|(uint32_t(uint8_t(it->second))<<8);
        if(check_&&naming_&&script_frame()%4==1)record_.words[1]|=0x40000000;
        // Test: T3K_HOLD_BUTTONS=<hex>[:picture] holds these game buttons in a check run from that picture on (menus
        // wait for every button to be released, so start it in play; e.g. 1:3300 with --check-combat).
        if(check_){static const char* hold=std::getenv("T3K_HOLD_BUTTONS");
            if(hold){const char* at=std::strchr(hold,':');if(!at||frames_>=std::strtoull(at+1,nullptr,10))record_.words[1]|=uint32_t(std::strtoul(hold,nullptr,16))<<16;}}
        if(suppress_&&check_)suppress_=false;   // scripted input is not a held physical button (and save/load continuity tests need it)
        if(suppress_){bool held=(record_.words[1]>>16)!=0;record_.words[1]=0;mouseDelta_=0;suppress_=held;}
        return true;
    }
    // Test switch T3K_FAKE_REFRESH_HZ=N (with --novsync): a present waits for the next refresh of an N Hz display, as
    // vsync does - shows on a 120 Hz PC what a 60 / 90 Hz screen (the Steam Deck) does to the timing.
    void fake_vsync(){
        static const double hz=std::getenv("T3K_FAKE_REFRESH_HZ")?std::atof(std::getenv("T3K_FAKE_REFRESH_HZ")):0;
        if(hz<=0)return;
        static const uint64_t base=SDL_GetTicksNS();const uint64_t period=uint64_t(1e9/hz),now=SDL_GetTicksNS();
        const uint64_t next=base+((now-base)/period+1)*period;SDL_DelayPrecise(next-now);
    }
    void draw_overlay(){
        auto now=SDL_GetTicksNS();++displayFrames_;
        if(!rateFrom_){rateFrom_=now;rateFrames_=frames_;}
        if(now-rateFrom_>=1000000000ULL){
            char label[100];double seconds=(now-rateFrom_)*1e-9;
            std::snprintf(label,sizeof(label),"%.1f pictures/s  %.1f presents/s",(frames_-rateFrames_)/seconds,displayFrames_/seconds);
            rateLabel_=label;rateFrom_=now;rateFrames_=frames_;displayFrames_=0;
        }
        int w=0,h=0;SDL_GetRenderOutputSize(renderer_,&w,&h);
        if(settings::Num("show_rates",0)!=0)pixfont::Text(renderer_,rateLabel_,10,10,2,{1,0.3f,1},1,-1,0);
        menu::DrawToast(renderer_,w,h,now);
    }
    uint64_t rateFrom_=0,rateFrames_=0,displayFrames_=0;std::string rateLabel_="Native Tempest 3000";
    void toggle_fullscreen(){bool value=(SDL_GetWindowFlags(window_)&SDL_WINDOW_FULLSCREEN)==0;if(SDL_SetWindowFullscreen(window_,value))settings::Save("fullscreen",value?"1":"0");}
    bool presentationOutput_=false;
    SDL_Texture* scene_=nullptr;int sceneWidth_=0,sceneHeight_=0;float sceneAspect_=4.f/3;
    NativeCamera camera_;
    bool invulnerable_=false;
    uint32_t bindHeld_=0;double rate_=24,speedFrom_=24,speedTo_=24;uint64_t speedTime_=0,pauseStart_=0;
    NativeSceneClock virtualClock_;uint64_t authoredFrames_=0,sceneFineFrames_=0;SceneCadence pendingScene_{},stepScene_{};
    NativeTimingTrace timingTrace_{collection.timingTrace};
    SimulationStep step_{};uint64_t fineFrames_=0,gameplayUpdates_=0;bool presentThisFrame_=true;
    uint64_t fineWindowStart_=0,fineActiveNs_=0;
    uint64_t nextFinePresent_=0,finePresents_=0,fineDraws_=0,lastPresent_=0;
    std::optional<unsigned> combatPattern_;
    NativeMedia& media_;NativeAudioStreamQueue& stream_;NativeAudioBackend& audio_;SDL_Window* window_;SDL_Renderer* renderer_;SDL_AudioStream* device_=nullptr;SDL_Gamepad* pad_=nullptr;bool menuTestOpened_=false;uint64_t menuPresents_=0;
    NativeMouseSpinner mouse_;NativeControllerPort record_{};std::vector<NiseStreamRead> pending_;
    std::map<uint64_t,uint16_t> scheduled_;
    std::map<uint64_t,double> motion_;
    std::map<uint64_t,int8_t> axes_;
    uint64_t frames_=0,epoch_=0,due_=0,scriptAt_=0;uint16_t script_=0;int mouseDelta_=0;bool check_=false,timed_=false,active_=false,quit_=false,sampled_=false,mouseMode_=false,suppress_=false,reseed_=false,naming_=false,failed_=false;
};
}
