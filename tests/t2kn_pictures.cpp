// t2kn_pictures.cpp - every picture native Tempest 2000 shows, as hashes (2026-12-08): proves the collection's
// changes to Frogacuda's game code leave his pictures exactly as they were. Built twice: against src/t2k_runtime/game
// (t2kn_pictures_test) and, with -DT2KN_REFERENCE=<his game sources as received>, against those (t2kn_pictures_ref);
// the two outputs must be identical. Scripted pad play (as t2kn_state) for S seconds of game time.
//   t2kn_pictures <cartridge.jag> <original|enhanced> [seconds=120]  -> one line per picture: n, game time, hash
// enhanced = his Enhanced on the CPU (native buffers at scale 2, vector web, glowing stars, solid models, a wide
// viewport). His version 2 (2026-12-08) draws Enhanced on the GPU only, so this mode stops the game there: original only.
#include "cartridge_runtime.h"
#include "cartridge_settings.h"

#include <array>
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
uint64_t Fnv(const void* data,size_t n,uint64_t h=14695981039346656037ull){
    auto* p=static_cast<const uint8_t*>(data);
    for(size_t i=0;i<n;++i)h=(h^p[i])*1099511628211ull;
    return h;
}
struct Output final : CartridgeOutput {
    uint32_t master_hz=26590906;
    bool enhanced=false;
    uint64_t now=0,pictures=0;
    void video(std::span<const uint16_t>,ControllerMatrix&) override {}
    void audio(StereoSample) override {}
    bool enhanced_graphics() const override {return enhanced;}
    unsigned framebuffer_scale() const override {return enhanced?2:0;}
    unsigned viewport_width(unsigned base) const override {return enhanced?base+2*60:base;}
    bool enhanced_models() const override {return enhanced;}
    bool enhanced_web() const override {return enhanced;}
    bool enhanced_stars() const override {return enhanced;}
    unsigned host_mix_rate() const override {return 48000;}
    unsigned display_rate() const override {return 60000;}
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
    void print(uint64_t h,unsigned w,unsigned hgt){
        std::printf("%llu %.4f %ux%u %016llx\n",(unsigned long long)pictures++,double(now)/master_hz,w,hgt,(unsigned long long)h);
    }
    void display_picture(std::span<const uint16_t> cry) override {print(Fnv(cry.data(),cry.size_bytes()),unsigned(cry.size()),0);}
    void display_frame(const FrameImage& f) override {print(Fnv(f.rgb.data(),f.rgb.size()*4),f.width,f.height);}
};
}

int main(int argc,char** argv){
    if(argc<3){std::fprintf(stderr,"usage: t2kn_pictures <cartridge.jag> <original|enhanced> [seconds]\n");return 2;}
    std::ifstream f(argv[1],std::ios::binary);
    if(!f){std::printf("SKIP: no cartridge at %s\n",argv[1]);return 0;}
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)),{});
    MemoryEeprom eeprom;Output out;out.enhanced=std::strcmp(argv[2],"original")!=0;
    const double seconds=argc>3?std::atof(argv[3]):120;
    CartridgeRuntime rt(rom,VideoRegion::Ntsc,eeprom,out);
    while(double(rt.now())/out.master_hz<seconds){out.now=rt.now();rt.step_foreground();out.now=rt.now();}
    return 0;
}
