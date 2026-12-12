#pragma once
#include "elapsed_motion.h"
namespace tempest2000 {
struct NativePlayer {
    GameAddress player=no_object;
    uint64_t timestamp=0,fire_ready=0;
    int64_t distance_remainder=0;
    double digital_velocity=0;
    uint64_t jump_start=0;
    int32_t jump_depth=0,jump_velocity=0;
    struct JumpPose{int32_t depth,velocity;bool landed;};
    static JumpPose jump_pose(int32_t depth,int32_t velocity,double elapsed_60ths);
    bool place_jump(GameMemory&,uint64_t,const ElapsedMotion&) const;
    void sample(GameMemory&,ElapsedMotion&);
};
}
