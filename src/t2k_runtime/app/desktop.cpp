#include "desktop_window.h"
using namespace t2k_desktop;
namespace {
struct Desktop : Window {
    std::array<SDL_Gamepad*,2> pads{};
    bool mouse_rotary=false;
    unsigned rotor_index=0;
    float rotor_fraction=0;
    void attach(SDL_JoystickID id){
        if(SDL_GetGamepadFromID(id))return;
        for(auto& pad:pads)if(!pad){pad=SDL_OpenGamepad(id);break;}
    }
    void open(VideoRegion region){Window::open(region);
        int count=0;auto* ids=SDL_GetGamepads(&count);
        for(int i=0;i<count;++i)attach(ids[i]);SDL_free(ids);
    }
    ~Desktop(){for(auto* pad:pads)if(pad)SDL_CloseGamepad(pad);}
    void sample_input(GameMemory& memory,ControllerMatrix& controls) override{
        SDL_Event event{};
        while(SDL_PollEvent(&event)){
            if(event.type==SDL_EVENT_QUIT)quit=true;
            if(event.type==SDL_EVENT_KEY_DOWN && event.key.scancode==SDL_SCANCODE_ESCAPE)quit=true;
            if(event.type==SDL_EVENT_GAMEPAD_ADDED)attach(event.gdevice.which);
            if(event.type==SDL_EVENT_GAMEPAD_REMOVED)for(auto& pad:pads){
                if(pad && SDL_GetGamepadID(pad)==event.gdevice.which){SDL_CloseGamepad(pad);pad=nullptr;}
            }
        }
        const bool rotary=(memory.read_byte(0x80b0)&8)!=0;
        if(rotary!=mouse_rotary){
            require(SDL_SetWindowRelativeMouseMode(window,rotary));
            mouse_rotary=rotary;rotor_fraction=0;rotor_index=0;
            float dx,dy;SDL_GetRelativeMouseState(&dx,&dy);
        }
        auto& rotor=controls.pads[0];rotor.rotary=rotary;
        if(rotary){
            float dx,dy;SDL_GetRelativeMouseState(&dx,&dy);
            rotor_fraction+=dx;
            // The cartridge samples one quadrature contact per timer interrupt.
            // Preserve extra mouse movement for subsequent polls so a burst of
            // three or four contacts cannot appear reversed or stationary.
            const int contact=rotor_fraction>=1 ? 1 : rotor_fraction<=-1 ? -1 : 0;
            rotor_fraction-=float(contact);
            rotor_index=(rotor_index-unsigned(contact))&3;
            rotor.rotary_phase=memory.read_byte(0x8110cd+rotor_index);
        }
        const auto* keys=SDL_GetKeyboardState(nullptr);
        using B=JaguarButton;
        static constexpr std::pair<SDL_Scancode,B> keyboard[]={
            {SDL_SCANCODE_UP,B::Up},{SDL_SCANCODE_DOWN,B::Down},{SDL_SCANCODE_LEFT,B::Left},{SDL_SCANCODE_RIGHT,B::Right},
            {SDL_SCANCODE_Z,B::A},{SDL_SCANCODE_X,B::B},{SDL_SCANCODE_C,B::C},{SDL_SCANCODE_RETURN,B::Pause},{SDL_SCANCODE_TAB,B::Option},
            {SDL_SCANCODE_1,B::One},{SDL_SCANCODE_2,B::Two},{SDL_SCANCODE_3,B::Three},{SDL_SCANCODE_4,B::Four},{SDL_SCANCODE_5,B::Five},
            {SDL_SCANCODE_6,B::Six},{SDL_SCANCODE_7,B::Seven},{SDL_SCANCODE_8,B::Eight},{SDL_SCANCODE_9,B::Nine},{SDL_SCANCODE_0,B::Zero},
            {SDL_SCANCODE_LEFTBRACKET,B::Star},{SDL_SCANCODE_RIGHTBRACKET,B::Hash}};
        static constexpr std::pair<SDL_GamepadButton,B> gamepad[]={
            {SDL_GAMEPAD_BUTTON_DPAD_UP,B::Up},{SDL_GAMEPAD_BUTTON_DPAD_DOWN,B::Down},
            {SDL_GAMEPAD_BUTTON_DPAD_LEFT,B::Left},{SDL_GAMEPAD_BUTTON_DPAD_RIGHT,B::Right},
            {SDL_GAMEPAD_BUTTON_WEST,B::A},{SDL_GAMEPAD_BUTTON_SOUTH,B::B},{SDL_GAMEPAD_BUTTON_EAST,B::C},
            {SDL_GAMEPAD_BUTTON_START,B::Pause},{SDL_GAMEPAD_BUTTON_BACK,B::Option}};
        for(unsigned player=0;player<2;++player){
            auto& pad=controls.pads[player];pad.buttons=0;
            if(player==0)for(const auto& [key,button]:keyboard)if(keys[key])pad.press(button,true);
            if(pads[player])for(const auto& [key,button]:gamepad)
                if(SDL_GetGamepadButton(pads[player],key))pad.press(button,true);
        }
    }

};
}
int main(int argc,char** argv){
    try{
        if(argc<2 || argc>3 || (argc==3 && std::string_view(argv[2])!="--pal"))
            throw std::runtime_error("Usage: tempest2000 cartridge.jag [--pal]");
        std::ifstream f(std::filesystem::u8path(argv[1]),std::ios::binary);
        std::vector<uint8_t> rom(std::istreambuf_iterator<char>(f),{});
        uint64_t hash=14695981039346656037ull;
        for(auto byte:rom)hash=(hash^byte)*1099511628211ull;
        if(rom.size()!=0x200000 || hash!=0x0030407d0269ce03ull)
            throw std::runtime_error("Supply the supported 1994 Jaguar Tempest 2000 cartridge image");
        auto region=argc==3?VideoRegion::Pal:VideoRegion::Ntsc;
        Desktop desktop;desktop.open(region);
        char* pref=SDL_GetPrefPath("Frogacuda","Tempest2000");require(pref!=nullptr);
        const auto dir=std::filesystem::u8path(pref);SDL_free(pref);
        FileEeprom save(dir/"cartridge.eeprom");CartridgeRuntime game(rom,region,save,desktop);
        while(!desktop.quit)game.step_foreground();
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
