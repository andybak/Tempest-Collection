#include "collection_window.h"
#include "runlog.h"
#include "crash_report.h"
#include "sampler.h"
#include "crt_menu.h"
namespace {
std::vector<uint8_t> cartridge(const fs::path& file){
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=0x200000)return {};
    in.seekg(0);
    std::vector<uint8_t> data(0x200000);
    if(!in.read(reinterpret_cast<char*>(data.data()),data.size()))return {};
    uint64_t hash=14695981039346656037ull;
    for(auto b:data)hash=(hash^b)*1099511628211ull;
    if(hash!=0x0030407d0269ce03ull)return {};
    return data;
}
fs::path state_path(const fs::path& userdata){
    const int slot=std::clamp(int(settings::Num("state_slot",1)),1,5);
    return userdata/"states"/("t2kn_slot"+std::to_string(slot)+".state");
}
std::string slot_info(const fs::path& userdata){
    const auto p=state_path(userdata);
    const std::string slot="slot "+std::to_string(std::clamp(int(settings::Num("state_slot",1)),1,5));
    std::error_code ec;
    if(!fs::exists(p,ec))return slot+": empty";
    const auto t=std::chrono::clock_cast<std::chrono::system_clock>(fs::last_write_time(p,ec));
    const std::time_t tt=std::chrono::system_clock::to_time_t(t);
    char buf[64];std::strftime(buf,sizeof buf,"%d %b %H:%M",std::localtime(&tt));
    return slot+": "+buf;
}
// Between foreground steps: save to / load from the chosen slot; a message either way (also in the log).
void do_state(menu::Action action,CartridgeRuntime& game,Collection& host,const fs::path& userdata){
    std::string text;
    const auto path=state_path(userdata);
    if(action==menu::kSaveState){
        std::vector<uint8_t> data;game.save_state(data);
        std::error_code ec;fs::create_directories(path.parent_path(),ec);
        auto temp=path;temp+="."+std::to_string(SDL_GetTicksNS())+".tmp";
        bool ok=false;
        {std::ofstream o(temp,std::ios::binary);o.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));o.close();ok=o.good();}
        if(ok){fs::rename(temp,path,ec);ok=!ec;}
        if(!ok)fs::remove(temp,ec);
        text=ok?"State saved ("+slot_info(userdata)+")":"Save failed";
    }else{
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if(!f)text="No state in this slot";
        else{
            try{
                const auto size=f.tellg();
                if(size<=0 || size>64*1024*1024)throw std::runtime_error("invalid state file size");
                std::vector<uint8_t> data(static_cast<size_t>(size));
                f.seekg(0);
                if(!f.read(reinterpret_cast<char*>(data.data()),data.size()))throw std::runtime_error("incomplete state file");
                game.load_state(data);host.loaded_state(game.now());text="State loaded ("+slot_info(userdata)+")";}
            catch(const std::exception& e){text=std::string("Not loaded: ")+e.what();}
        }
    }
    std::fprintf(stderr,"t2k_native: %s\n",text.c_str());
    menu::Toast(text,SDL_GetTicksNS());
}
}
int main(int argc,char** argv){
    try{
        const fs::path base=fs::u8path(SDL_GetBasePath());
        fs::path file,userdata=base/"userdata";
        bool launcher=false;
        double quit_after=0;   // (collection) --quit-after=S (tests): exit after S seconds of game time
        for(int i=1;i<argc;++i){
            const std::string arg=argv[i];
            if(arg=="--from-launcher")launcher=true;
            else if(arg.starts_with("--userdata="))userdata=fs::u8path(arg.substr(11));
            else if(arg.starts_with("--quit-after="))quit_after=std::atof(arg.c_str()+13);
            else if(arg=="--t2500")t2k_vlm::tempest2500=true;   // (collection) TEMPEST 2500: the light synth mode
            else if(file.empty() && !arg.starts_with("--"))file=fs::u8path(arg);
            else throw std::runtime_error("Usage: t2k [cartridge.jag] [--from-launcher] [--userdata=folder] [--t2500]");
        }
        std::vector<uint8_t> rom;
        if(!file.empty())rom=cartridge(file);
        else for(auto dir:{base/"game",base}){
            std::error_code ec;
            for(auto& e:fs::directory_iterator(dir,ec)){
                if(!e.is_regular_file())continue;
                rom=cartridge(e.path());
                if(!rom.empty())break;
            }
            if(!rom.empty())break;
        }
        if(rom.empty())throw std::runtime_error("Put the 1994 Jaguar Tempest 2000 cartridge in the collection's game folder.");
        t2k_vlm::layer().search={base/"game",base};   // (collection) T2.5K: VirtualLightMachine.jag
        if(!file.empty())t2k_vlm::layer().search.push_back(fs::absolute(file).parent_path());
        fs::create_directories(userdata);
        if(launcher)runlog::Start(fs::absolute(userdata),"t2k_native"); // (collection) userdata\logs\t2k_native.log
        crash_report::Install();   // (collection) a crash writes what and where to that log
        sampler::Start();          // (collection) T2KN_SAMPLE=1: where the game step's CPU time goes
        if(std::getenv("T2KN_CRASH_TEST"))*static_cast<volatile int*>(nullptr)=1;   // (tests) the report itself
        settings::Load((userdata/"settings.txt").string());
        crt_menu::UseT2kDefaults();   // (collection) the owner's Remaster CRT++ tune
        volume::Init(userdata,"t2k");
        const auto region=VideoRegion::Ntsc;
        Collection host;host.open(region);
        t2k_menu::Install(launcher,host.Window::enhanced_graphics(),t2k_vlm::tempest2500);
        if(t2k_vlm::tempest2500)SDL_SetWindowTitle(host.window,"Tempest 2500");
        if(settings::Num("fullscreen",0))require(SDL_SetWindowFullscreen(host.window,true));
        host.use_monitor_clock();
        SDL_SetRenderVSync(host.renderer,std::getenv("T2KN_NO_VSYNC_TEST")?0:1);
        // (collection) tests: T2KN_WINDOW=WxH, the window's size; T2KN_WINSHOT=N:file.bmp,...
        if(const char* s=std::getenv("T2KN_WINDOW")){
            int w=0,h=0;if(std::sscanf(s,"%dx%d",&w,&h)==2)SDL_SetWindowSize(host.window,w,h);
        }
        if(const char* s=std::getenv("T2KN_WINSHOT"))
            for(const char* p=s;*p;){
                const char* colon=std::strchr(p,':');if(!colon)break;
                const char* comma=std::strchr(colon,',');
                host.winshots.push_back({std::strtoull(p,nullptr,10),comma?std::string(colon+1,comma):std::string(colon+1)});
                if(!comma)break;p=comma+1;
            }
        FileEeprom save(userdata/"tempest2000-native.eeprom");
        CartridgeRuntime game(rom,region,save,host);
        game.set_claw_input(&host.input,&host.second_input);
        menu::SetSlotInfo([&]{return slot_info(userdata);});
        // (collection) T2KN_STATE_TEST=S:save,S:load,... (tests): those menu actions at S seconds of game time.
        std::vector<std::pair<double,menu::Action>> scripted;
        if(const char* s=std::getenv("T2KN_STATE_TEST"))
            for(const char* p=s;*p;){
                const double at=std::atof(p);const char* colon=std::strchr(p,':');if(!colon)break;
                scripted.push_back({at,std::strncmp(colon+1,"save",4)==0?menu::kSaveState:menu::kLoadState});
                p=std::strchr(colon,',');if(!p)break;++p;
            }
        // (collection) T2KN_SET=S:key=value,... (tests): a setting changed at S seconds of game time, as the menu would
        struct SetAt{double at;std::string key,value;};
        std::vector<SetAt> set_at;
        if(const char* s=std::getenv("T2KN_SET"))
            for(std::string rest=s;!rest.empty();){
                const auto comma=rest.find(',');
                const std::string one=rest.substr(0,comma);
                const auto colon=one.find(':'),eq=one.find('=');
                if(colon!=std::string::npos && eq!=std::string::npos && eq>colon)
                    set_at.push_back({std::atof(one.c_str()),one.substr(colon+1,eq-colon-1),one.substr(eq+1)});
                if(comma==std::string::npos)break;
                rest=rest.substr(comma+1);
            }
        constexpr double master_hz=26590906;   // NTSC (the collection's region)
        while(!host.quit){
            game.step_foreground();
            const double t=double(game.now())/master_hz;
            if(!scripted.empty() && t>=scripted.front().first){host.state_request=scripted.front().second;scripted.erase(scripted.begin());}
            if(!set_at.empty() && t>=set_at.front().at){
                settings::Set(set_at.front().key,set_at.front().value);
                std::fprintf(stderr,"t2k_native: set %s=%s at %.1f s\n",set_at.front().key.c_str(),set_at.front().value.c_str(),t);
                set_at.erase(set_at.begin());
            }
            if(quit_after>0 && t>=quit_after)break;
            if(host.state_request!=menu::kNone){
                do_state(host.state_request,game,host,userdata);
                host.state_request=menu::kNone;
            }
        }
        menu::SetSlotInfo({});
        sampler::Stop();
        if(host.ft_on)std::fprintf(stderr,"frametimes: %llu pictures, %llu slow\n",(unsigned long long)host.ft_frames,(unsigned long long)host.ft_slow);
        return 0;
    }catch(const std::exception& e){
        std::fprintf(stderr,"t2k_native: %s\n",e.what());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Tempest 2000 (native)",e.what(),nullptr);
        return 1;
    }
}
