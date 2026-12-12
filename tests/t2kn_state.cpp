// t2kn_state.cpp - native Tempest 2000 save states replay exactly (ctest t2kn_state; skips without the cartridge).
// A runtime plays with scripted pad input (by game time) in Original graphics; at each save point it saves, plays
// on and records the game's RAM + scene after every foreground step. The state is then loaded into a fresh runtime
// and back into the first one; both must repeat the recording step for step.
//   t2kn_state_test <cartridge.jag> [seconds-after=8] [save points in s, default 20,45,70,95]
#include "cartridge_runtime.h"
#include "cartridge_settings.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace tempest2000;

namespace {
struct MemoryEeprom final : CartridgeEeprom {
    std::array<uint16_t,64> words{};
    uint16_t read(unsigned a) override {return words[a&63];}
    void write(unsigned a,uint16_t v) override {words[a&63]=v;}
};
// Original graphics at 60 Hz pictures, host audio on (3D sound) as in the collection; nothing is shown.
struct Output final : CartridgeOutput {
    uint32_t master_hz=26590906;
    void video(std::span<const uint16_t>,ControllerMatrix&) override {}
    void audio(StereoSample) override {}
    // T2KN_STATE_ENHANCED=<scale>: Frogacuda's enhanced graphics (native buffers drawn on the CPU) instead.
    unsigned scale=std::getenv("T2KN_STATE_ENHANCED")?unsigned(std::atoi(std::getenv("T2KN_STATE_ENHANCED"))):0;
    bool enhanced_graphics() const override {return scale!=0;}
    unsigned framebuffer_scale() const override {return scale;}
    unsigned host_mix_rate() const override {return 48000;}
    unsigned display_rate() const override {return 60000;}
    // Scripted play: a fire tap every 1.5 s (starts games, picks webs), fire held in bursts, the claw swept.
    void sample_input(GameMemory&,ControllerMatrix& ports) override {
        const double t=double(now)/master_hz;
        auto& pad=ports.pads[0];pad={};
        const double cycle=t-1.5*std::floor(t/1.5);
        pad.press(JaguarButton::B,cycle<0.1 || (t>30 && std::fmod(t,0.4)<0.2));
        const double sweep=std::fmod(t,5.0);
        pad.press(JaguarButton::Left,t>30 && sweep<1.2);
        pad.press(JaguarButton::Right,t>30 && sweep>2.5 && sweep<3.4);
        pad.press(JaguarButton::C,t>30 && std::fmod(t,23.0)<0.05);
    }
    uint64_t now=0;
};
struct Run {
    MemoryEeprom eeprom;Output out;CartridgeRuntime rt;
    explicit Run(const std::vector<uint8_t>& rom):rt(rom,VideoRegion::Ntsc,eeprom,out){}
    void step(){out.now=rt.now();rt.step_foreground();out.now=rt.now();}
};
uint64_t Hash(const CartridgeRuntime& rt){
    uint64_t h=14695981039346656037ull;
    auto mix=[&](const uint8_t* p,size_t n){for(size_t i=0;i<n;++i)h=(h^p[i])*1099511628211ull;};
    auto ram=rt.memory().ram_bytes(0,0x200000);mix(ram.data(),ram.size());
    // the scene's fields one by one (its raw bytes include padding, which differs between runtimes)
    const auto& s=rt.session();
    const int64_t fields[]={int(s.scene),int(s.input),s.fade.saved_reset,s.fade.finished,s.saved_web,s.scores_after_game,
        s.score_rank,int(s.prompt),s.bonus.saved_camera_depth,int(s.bonus.phase),s.bonus.tunnel,s.bonus.fade.saved_reset,
        s.bonus.fade.finished,int(s.menu.phase),int(s.menu.input),s.menu.fade.saved_reset,s.menu.fade.finished,
        s.menu.saved_mode,s.menu.saved_web,s.choice.saved_solid_web,int(s.choice.phase),s.choice.fade.saved_reset,
        s.choice.fade.finished};
    mix(reinterpret_cast<const uint8_t*>(fields),sizeof fields);
    const auto t=rt.now();mix(reinterpret_cast<const uint8_t*>(&t),sizeof t);
    return h;
}
}

int main(int argc,char** argv){
    if(argc<2){std::fprintf(stderr,"usage: t2kn_state_test <cartridge.jag> [seconds-after] [points]\n");return 2;}
    std::ifstream f(argv[1],std::ios::binary);
    if(!f){std::printf("SKIP: no cartridge at %s\n",argv[1]);return 0;}
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)),{});
    if(rom.size()!=0x200000){std::printf("SKIP: not the 2 MiB cartridge\n");return 0;}
    const double after=argc>2?std::atof(argv[2]):8;
    std::vector<double> points={20,45,70,95};
    if(argc>3){points.clear();for(const char* p=argv[3];*p;){points.push_back(std::atof(p));p=std::strchr(p,',');if(!p)break;++p;}}
    const auto t0=std::chrono::steady_clock::now();
    Run a(rom);
    const double hz=a.out.master_hz;
    int failures=0;
    uint64_t steps=0;
    for(double point:points){
        while(a.rt.now()<uint64_t(point*hz)){a.step();++steps;}
        std::vector<uint8_t> state;a.rt.save_state(state);
        if(const char* dir=std::getenv("T2KN_STATE_WRITE")){   // tests: keep each state (DIR/at<S>.state)
            std::ofstream(std::string(dir)+"/at"+std::to_string(int(point))+".state",std::ios::binary)
                .write(reinterpret_cast<const char*>(state.data()),std::streamsize(state.size()));
        }
        const auto eeprom_at_save=a.eeprom.words;
        const auto scene=int(a.rt.session().scene);
        std::vector<uint64_t> want;
        const uint64_t until=a.rt.now()+uint64_t(after*hz);
        while(a.rt.now()<until){a.step();++steps;want.push_back(Hash(a.rt));}
        // the same runtime, back to the state; and a fresh one (booted, then loaded)
        // (the cartridge EEPROM - scores, options - is not in a state, as in the game the file stays; the fresh
        // runtime gets the same contents as the first had at the save)
        Run b(rom);b.step();b.eeprom.words=eeprom_at_save;
        for(int which=0;which<2;++which){
            Run& r=which?b:a;
            r.rt.load_state(state);
            size_t i=0;
            for(;i<want.size();++i){r.step();if(Hash(r.rt)!=want[i])break;}
            const char* who=which?"fresh runtime":"same runtime";
            if(i<want.size()){
                ++failures;
                std::printf("FAIL at %.0f s (scene %d), %s: differs at step %zu of %zu (game time %.3f s)\n",point,scene,who,i,
                            want.size(),r.rt.now()/hz);
            }else std::printf("ok   at %.0f s (scene %d), %s: %zu steps identical, state %zu bytes\n",point,scene,who,
                              want.size(),state.size());
        }
        // a.rt now continues from the end of the replay, as it did the first time
        if(std::getenv("T2KN_STATE_DIFF")){   // both from the state in lockstep: the first RAM bytes that differ
            Run c(rom);c.step();c.eeprom.words=eeprom_at_save;c.rt.load_state(state);
            std::vector<uint8_t> back;a.rt.save_state(back);
            a.rt.load_state(state);
            for(size_t i=0;i<want.size();++i){
                a.step();c.step();
                auto x=a.rt.memory().ram_bytes(0,0x200000),y=c.rt.memory().ram_bytes(0,0x200000);
                if(a.rt.now()!=c.rt.now())std::printf("  step %zu: time %llu vs %llu\n",i,(unsigned long long)a.rt.now(),(unsigned long long)c.rt.now());
                int shown=0;
                for(size_t j=0;j<x.size() && shown<12;++j)if(x[j]!=y[j]){std::printf("  step %zu: $%06zx %02x vs %02x\n",i,j,x[j],y[j]);++shown;}
                if(shown || a.rt.now()!=c.rt.now())break;
            }
            a.rt.load_state(back);
        }
    }
    // a damaged state is refused and leaves the game as it was
    {
        std::vector<uint8_t> state;a.rt.save_state(state);
        const auto before=Hash(a.rt);
        std::vector<uint8_t> cut(state.begin(),state.begin()+state.size()/2);
        bool refused=false;
        try{a.rt.load_state(cut);}catch(const std::exception& e){refused=true;std::printf("ok   cut state refused: %s\n",e.what());}
        if(!refused || Hash(a.rt)!=before){++failures;std::printf("FAIL cut state: refused %d, game unchanged %d\n",refused,Hash(a.rt)==before);}
    }
    const double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
    std::printf("%s: %llu foreground steps, %.1f s of game time, %.1f s to run\n",failures?"FAILED":"PASSED",
                (unsigned long long)steps,a.rt.now()/hz,secs);
    return failures?1:0;
}
