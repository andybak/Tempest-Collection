#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>

namespace tempest2000::profile {
using Clock=std::chrono::steady_clock;
enum Stage { logic_wait, picture_wait, photons, worker_join, object_scan, expand, upload, present, text, worker_a, worker_b, count };
enum class Work { other, session, device_step, presentation, snapshot, world, objects, web, effects, raster, measured, count };
struct Counters {
    std::array<int64_t,static_cast<unsigned>(Work::count)> exclusive_ns{};
    unsigned instance_draws=0,instance_count=0;
    unsigned gpu_fields=0,beams=0,page_reads=0;
    unsigned fields=0,largest=0,upper=0,lower=0;
    std::array<int64_t,count> us{};
    unsigned batches=0,stars=0,skipped=0;
};
inline thread_local bool active=false;
// (collection) the game step is running (app/collection/sampler.h reads it from its own thread; set only when sampling)
inline std::atomic<bool> in_session{false};
inline bool sampling=false;
inline std::atomic<unsigned> gpu_reads{0},gpu_downloads{0};   // (collection) read-backs that wait for the GPU (sampler report)
inline std::atomic<bool> waiting{false};   // (collection) the main thread waits for the display (sampler: not counted)
struct Waiting{bool on=sampling;Waiting(){if(on)waiting=true;}~Waiting(){if(on)waiting=false;}};
struct InSession{bool on=sampling && !in_session.exchange(true);~InSession(){if(on)in_session=false;}};
inline thread_local Counters counters;
inline thread_local Work current=Work::other;
inline thread_local Clock::time_point since;
inline thread_local unsigned generation=0;
inline void charge(Clock::time_point now){
    counters.exclusive_ns[static_cast<unsigned>(current)]+=std::chrono::duration_cast<std::chrono::nanoseconds>(now-since).count();
    since=now;
}
struct Scope {
    bool enabled=active;
    unsigned id=generation;
    Work previous=current;
    explicit Scope(Work work){
        if(enabled){charge(Clock::now());current=work;}
    }
    ~Scope(){if(enabled && active && id==generation){charge(Clock::now());current=previous;}}
};
struct Timer {
    Scope scope{Work::measured};
    Stage stage;
    bool enabled=active;
    Clock::time_point start;
    explicit Timer(Stage s):stage(s){if(enabled)start=Clock::now();}
    ~Timer(){if(enabled && active)counters.us[stage]+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();}
};
}
