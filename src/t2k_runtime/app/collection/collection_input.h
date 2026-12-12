#pragma once
#include "game_memory.h"
#include "settings.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

// Collection control algorithms adapted from jedeyesniv-art/Tempest-Collection.
namespace t2k_collection {
using namespace tempest2000;
struct Stick { double lx=0,ly=0; bool digital=false; };
class Input final : public ClawInput {
    static constexpr uint32_t kWebX=0xc986,kWebPtab=0xc988,kWebMax=0xc990,kConnect=0xdb3e;
    static constexpr uint32_t kZ=0xe9b0,kAuto=0xe9b6,kT2kMax=0xe9ee,kMainloopRoutine=0xe374,kDrawOo=0x802e26;
    int g_dir=0,g_target=-1;
    double g_held=0,g_release_left=0;
    double g_release_v0=0,pending_mouse=0;
    uint32_t g_target_web=0;
double Smoothstep(double x) {
  x = std::clamp(x, 0.0, 1.0);
  return x * x * (3 - 2 * x);
}

double LrVelocity(const Stick& p,double elapsed) {
  double dz = settings::Num("lr_deadzone", 0.2);
  double d = (std::fabs(p.lx) - dz) / (1 - dz);
  if (d > 0) {
    d = std::min(d, 1.0);
    int sgn = p.lx < 0 ? -1 : 1;
    if (sgn != g_dir) { g_dir = sgn; g_held = 0; }
    g_held+=elapsed;
    double frames = std::max(1.0, settings::Num("lr_ramp_frames", 20));
    double r0 = std::clamp(settings::Num("lr_ramp_start", 0.05), 0.0, 1.0);
    double ramp = r0 + (1 - r0) * Smoothstep(g_held / frames);
    double v = sgn * settings::Num("lr_max_speed", 0.41) * std::pow(d, settings::Num("lr_curve", 1.5)) * ramp;
    g_release_left = int(settings::Num("lr_release_frames", 3));
    g_release_v0 = v;
    return v;
  }
  g_dir = 0;
  g_held = 0;
  if (g_release_left > 0) {
    int n = int(settings::Num("lr_release_frames", 3));
    const double k = n - g_release_left + elapsed;
    g_release_left=std::max(0.,g_release_left-elapsed);
    return g_release_v0 * std::clamp(1.0 - k / (n + 1),0.,1.);
  }
  return 0;
}

struct Lane { double x, y, angle; };

std::vector<Lane> Lanes(const GameMemory& memory,int n) {
  std::vector<Lane> out;
  uint32_t p = memory.read_long(kWebPtab) & 0xFFFFFF;
  double wx = int16_t(memory.read_word(kWebX));
  for (int i = 0; i < n; ++i) {
    double x0 = int16_t(memory.read_word(p + 4 * i)) - wx, y0 = int16_t(memory.read_word(p + 4 * i + 2)) - 8;
    double x1 = int16_t(memory.read_word(p + 4 * i + 4)) - wx, y1 = int16_t(memory.read_word(p + 4 * i + 6)) - 8;
    Lane l{(x0 + x1) / 2, (y0 + y1) / 2, 0};
    l.angle = std::atan2(l.y, l.x);
    out.push_back(l);
  }
  return out;
}

double AngleDist(double a, double b) {
  double d = std::fabs(a - b);
  while (d > 2 * std::numbers::pi) d -= 2 * std::numbers::pi;
  return std::min(d, 2 * std::numbers::pi - d);
}

double AimVelocity(const GameMemory& memory,const Stick& p, uint32_t claw) {
  int n = memory.read_word(kWebMax);
  if (n < 2 || n > 64) return 0;
  bool closed = memory.read_word(kConnect) != 0;
  uint32_t web = memory.read_long(kWebPtab);
  if (web != g_target_web) { g_target = -1; g_target_web = web; }
  auto lanes = Lanes(memory,n);

  double mag = std::hypot(p.lx, p.ly);
  if (mag >= settings::Num("aim_threshold", 0.55)) {
    std::vector<double> cost(n);
    double width;
    if (closed) {
      double a = std::atan2(p.ly, p.lx);
      for (int i = 0; i < n; ++i) cost[i] = AngleDist(a, lanes[i].angle);
      width = 2 * std::numbers::pi / n;
    } else {
      double lo = 1e9, hi = -1e9;
      for (auto& l : lanes) { lo = std::min(lo, l.x); hi = std::max(hi, l.x); }
      double tx = lo + (std::clamp(double(p.lx), -1.0, 1.0) + 1) / 2 * (hi - lo);
      for (int i = 0; i < n; ++i) cost[i] = std::fabs(tx - lanes[i].x);
      width = (hi - lo) / std::max(1, n - 1);
    }
    int best = int(std::min_element(cost.begin(), cost.end()) - cost.begin());
    if (g_target < 0 || g_target >= n ||
        cost[best] < cost[g_target] - settings::Num("aim_hysteresis", 0.3) * width)
      g_target = best;
  }
  if (g_target < 0) return 0;

  double pos = int32_t(memory.read_long(claw + 16)) / 65536.0;
  double diff = (g_target + 0.5) - pos;
  if (closed) {
    while (diff > n / 2.0) diff -= n;
    while (diff < -n / 2.0) diff += n;
  }
  if (std::fabs(diff) < 0.02) return 0;
  double vmax = settings::Num("aim_max_speed", 0.6);
  double v = std::min(vmax, std::fabs(diff) * settings::Num("aim_gain", 0.45));
  v = std::min(std::fabs(diff), std::max(v, 0.06));
  return diff < 0 ? -v : v;
}


public:
    Stick stick;
    void reset_motion(){
        g_dir=g_held=g_release_left=0;
        g_target=-1;
        pending_mouse=0;
    }
    void mouse(float dx){
        const auto gain=std::clamp(settings::Num("t2k_mouse",1),0.0,5.0);
        if(gain==0)pending_mouse=0;
        else pending_mouse=std::clamp(pending_mouse+dx*gain/64*(settings::Num("t2k_mouse_reverse",0)?-1:1),-3.0,3.0);
    }
    BonusInput bonus_input() override{
        const double deadzone=std::clamp(settings::Num("direct_deadzone",.12),0.,.5);
        const double curve=std::clamp(settings::Num("direct_curve",2.),1.,3.);
        const auto axis=[&](double value){
            const auto travel=std::clamp((std::abs(value)-deadzone)/(1.-deadzone),0.,1.);
            return std::copysign(std::pow(travel,curve),value);
        };
        const double steps=pending_mouse/.375;
        pending_mouse=0;
        if(settings::Str("stick_mode","lr")=="direct")return {axis(stick.lx),axis(stick.ly),steps,true};
        // (collection) left / right scaled by "Bonus round steering" (owner, 2026-12-08: full speed was much too
        // twitchy; 50% by default)
        const double steer=std::clamp(settings::Num("t2k_bonus_steer",50),10.,100.)/100;
        return {axis(stick.lx)*steer,axis(stick.ly),steps};
    }
    std::optional<int32_t> velocity(const GameMemory& memory,GameAddress claw) override{
        return velocity_over(memory,claw,1.0);
    }
    std::optional<int32_t> velocity_over(const GameMemory& memory,GameAddress claw,double elapsed) override{
        const auto mode=settings::Str("stick_mode","lr");
        double speed;
        if(mode=="direct"){
            const double deadzone=std::clamp(settings::Num("direct_deadzone",.12),0.,.5);
            const double travel=std::clamp((std::abs(stick.lx)-deadzone)/(1.-deadzone),0.,1.);
            const double curve=std::clamp(settings::Num("direct_curve",2.),1.,3.);
            speed=std::copysign(.375*std::pow(travel,curve),stick.lx);
        }else if(mode=="aim")speed=AimVelocity(memory,stick,claw);
        else speed=LrVelocity(stick,elapsed);
        if(pending_mouse!=0){
            const double distance=std::clamp(pending_mouse,-0.75*elapsed,0.75*elapsed);
            speed=elapsed>0?distance/elapsed:0;
            pending_mouse-=distance;
            const auto position=int32_t(memory.read_long(claw+16))/65536.0+speed*elapsed;
            if(!memory.read_word(kConnect) && (position<0 || position>=memory.read_word(kWebMax)))pending_mouse=0;
        }else if(stick.digital)return {};
        return int32_t(std::lround(speed*65536));
    }
static constexpr uint32_t kRoutine = 0xE326;
static constexpr uint32_t kTheOption = 0x83E6;
static constexpr uint32_t kSelected = 0x7FD2;
static constexpr uint32_t kMisstit = 0xEA46;
static constexpr uint32_t kOselector = 0x80476A, kSeldb = 0x8048CA;   // do_choose's routines
static constexpr uint32_t kZoomto = 0x802F3A, kWaitfor = 0x802F68, kZprev = 0x8030F6, kZnext = 0x803176, kZshow = 0x8031EA;   // level select
static constexpr uint32_t kOption1 = 0x8141CC, kOption2 = 0x7E02, kOption3 = 0x7FDE, kOption4 = 0x814590, kOption5 = 0x8026,
                   kOption6 = 0x814356, kOption7 = 0x81436E, kOption8 = 0x83C6, kOption9 = 0x814386,
                   kOption10 = 0x81439A, kOption11 = 0x8143B2;
int g_back_fire = 0;          // frames Jag B is still held to confirm an exit item
bool g_back_restore = false;  // put the level unlocks back once the reset has cleared z
bool g_back_saw_z = false;
uint16_t g_back_levels[4] = {};

// What B does on the current screen: -2 none, -1 the reset, else the exit item to select.
int BackAction(const GameMemory& memory) {
  if (g_back_fire > 0 || g_back_restore || memory.read_word(kZ) != 0) return -2;
  const uint32_t routine = memory.read_long(kRoutine);
  if (memory.read_long(kMainloopRoutine) == kDrawOo &&
      (routine == kZoomto || routine == kWaitfor || routine == kZprev || routine == kZnext || routine == kZshow))
    return -1;
  if (routine != kOselector && routine != kSeldb) return -2;
  switch (memory.read_long(kTheOption)) {
    case kOption2: return 3;    // past the end: gameopt falls through to game select
    case kOption3: return 2;    // exit
    case kOption4: return 3;    // exit
    case kOption5: return 2;    // exit
    case kOption6: return 2;    // exit
    case kOption11: return 0;   // no! no! no!
    case kOption1: case kOption7: case kOption8: case kOption9: case kOption10: return -1;
    default: return -2;
  }
}

bool MenuScreen(const GameMemory& memory) { return BackAction(memory) != -2 || g_back_fire > 0; }

void MenuBack(GameMemory& memory) {
  const int a = BackAction(memory);
  if (a == -2) return;
  if (a >= 0) {
    memory.write_word(kSelected, uint16_t(a));
    g_back_fire = 4;
    return;
  }
  const uint32_t routine = memory.read_long(kRoutine);
  const bool to_title = (routine == kOselector || routine == kSeldb) && memory.read_long(kTheOption) == kOption1;
  for (int k = 0; k < 4; ++k) g_back_levels[k] = memory.read_word(kT2kMax + 2 * uint32_t(k));   // t2k_max / high, trad_max / high
  g_back_restore = true;
  g_back_saw_z = false;
  memory.write_word(kMisstit, to_title ? 0 : 1);
  memory.write_word(kAuto, 0);
  memory.write_word(kZ, 1);
}

bool MenuTick(GameMemory& memory) {
  if (g_back_restore) {   // rreset resets the levels while z is set, then clears z
    if (memory.read_word(kZ) != 0) {
      g_back_saw_z = true;
    } else if (g_back_saw_z) {
      for (int k = 0; k < 4; ++k) memory.write_word(kT2kMax + 2 * uint32_t(k), g_back_levels[k]);
      g_back_restore = false;
    }
  }
  if (g_back_fire > 0) {
    --g_back_fire;
    return true;
  }
  return false;
}

};
}
