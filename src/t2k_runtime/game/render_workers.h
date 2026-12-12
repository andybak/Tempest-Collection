#pragma once
#include "render_profile.h"
#include <thread>
#include <future>
#include <condition_variable>

namespace tempest2000 {
class RenderWorker {
    std::mutex mutex;
    std::condition_variable ready;
    std::packaged_task<void()> pending;
    bool stopping=false;
    std::thread thread;
public:
    RenderWorker():thread([this]{
        std::unique_lock lock(mutex);
        for(;;){
            ready.wait(lock,[&]{return stopping || pending.valid();});
            if(stopping)return;
            auto task=std::move(pending);
            lock.unlock();
            task();
            lock.lock();
        }
    }){}
    ~RenderWorker(){
        {std::lock_guard lock(mutex);stopping=true;}
        ready.notify_one();
        thread.join();
    }
    template<class Fn> auto submit(Fn fn){
        std::packaged_task<void()> task(std::move(fn));
        auto result=task.get_future();
        {std::lock_guard lock(mutex);pending=std::move(task);}
        ready.notify_one();
        return result;
    }
};
inline RenderWorker* render_workers(){
    thread_local RenderWorker workers[2];
    return workers;
}
template<class A,class B,class C> void render_batch(A first,B second,C foreground){
    auto* workers=render_workers();
    const bool recording=profile::active;
    std::array<int64_t,2> elapsed{};
    auto timed=[&](unsigned i,auto& fn){
        if(!recording){fn();return;}
        auto start=profile::Clock::now();
        fn();
        elapsed[i]=std::chrono::duration_cast<std::chrono::microseconds>(profile::Clock::now()-start).count();
    };
    auto a=workers[0].submit([&]{timed(0,first);});
    std::future<void> b;
    try{
        b=workers[1].submit([&]{timed(1,second);});
        foreground();
    }catch(...){
        a.wait();if(b.valid())b.wait();throw;
    }
    profile::Timer wait(profile::worker_join);
    if(profile::active)++profile::counters.batches;
    b.wait();a.get();b.get();
    if(recording){
        profile::counters.us[profile::worker_a]+=elapsed[0];
        profile::counters.us[profile::worker_b]+=elapsed[1];
    }
}
}
