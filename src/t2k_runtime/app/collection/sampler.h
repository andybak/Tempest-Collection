#pragma once
// (collection) T2KN_SAMPLE=1: a sampling CPU profiler for places we can't attach one (the Steam Deck under Proton).
// A thread pauses the main thread about every millisecond and records its call stack (as crash_report unwinds) and
// whether the game step (profile::in_session) was running. At exit the log gets the functions with the most samples
// in the game step, by own time (the sampled instruction) and by total time (anywhere on the stack), as
// module+offset of the function's start; read them against build\t2k_native.pdb (llvm-symbolizer --relative-address).
// T2KN_SAMPLE=all counts every sample, not only the game step's. T2KN_SAMPLE_FOR=S: a report every S seconds, each
// counting afresh (title, a level, a bonus round each get their own), and none at exit; runs that are killed keep them. Added 2026-12-09 for the Deck's 13-15 ms game step.
#ifdef _WIN32
#include <windows.h>
#include <atomic>
#include <thread>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../../game/render_profile.h"
#pragma comment(lib,"winmm")

namespace sampler {
struct State {
    HANDLE target=nullptr;
    std::atomic<bool> stop{false};
    std::thread thread;
    bool all=false;
    unsigned report_number=0;
    double seconds=0;
    DWORD64 stack_low=0,stack_high=0;   // the main thread's stack
    unsigned samples=0,kept=0,waited=0;
    std::unordered_map<DWORD64,unsigned> self,total;
    std::unordered_map<DWORD64,std::unordered_map<DWORD64,unsigned>> callers;   // own-time function -> its callers
};
inline State& state(){static State s;return s;}
// the start of the function holding pc (from its unwind table entry); pc itself when it has none
inline DWORD64 function_start(DWORD64 pc){
    DWORD64 base=0;
    if(auto* fe=RtlLookupFunctionEntry(pc,&base,nullptr))return base+fe->BeginAddress;
    return pc;
}
// Unwinds a copied stack; a frame it can't follow (a function's first instructions, a stale frame pointer) can make
// RtlVirtualUnwind read a wild address, so that ends the walk instead of the process.
inline int unwind(CONTEXT& ctx,DWORD64 low,DWORD64 high,DWORD64 shift,DWORD64 from,DWORD64 to,DWORD64* stack){
    int depth=0;
    __try{
        for(;depth<48 && ctx.Rip;){
            stack[depth++]=ctx.Rip;
            DWORD64 base=0;
            auto* fe=RtlLookupFunctionEntry(ctx.Rip,&base,nullptr);
            if(!fe)break;
            void* data=nullptr;DWORD64 frame=0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,ctx.Rip,fe,&ctx,&data,&frame,nullptr);
            // the unwound stack pointer must stay in the copy; a restored frame pointer into the real stack is moved over
            if(ctx.Rsp<low || ctx.Rsp+8>high)break;
            if(ctx.Rbp>=from && ctx.Rbp<to)ctx.Rbp+=shift;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return depth;
}
inline void take(State& s){
    // While the thread is paused only its registers and stack are copied (no locks: unwind lookups may take one the
    // paused thread holds - the first version hung at start-up); the copy is unwound after it runs again.
    static std::vector<uint8_t> copy(256*1024);
    if(SuspendThread(s.target)==DWORD(-1))return;
    CONTEXT ctx{};ctx.ContextFlags=CONTEXT_FULL;
    const bool got=GetThreadContext(s.target,&ctx)!=0;
    const bool session=profile::in_session.load(std::memory_order_relaxed);
    const bool waiting=profile::waiting.load(std::memory_order_relaxed);
    size_t size=0;
    if(got && ctx.Rsp>=s.stack_low && ctx.Rsp<s.stack_high){
        size=std::min<size_t>(copy.size(),size_t(s.stack_high-ctx.Rsp));
        std::memcpy(copy.data(),reinterpret_cast<const void*>(ctx.Rsp),size);
    }
    ResumeThread(s.target);
    DWORD64 stack[48];int depth=0;
    if(size){
        const DWORD64 from=ctx.Rsp,to=from+size,shift=reinterpret_cast<DWORD64>(copy.data())-from;
        const auto inside=[&](DWORD64 v){return v>=from && v<to;};
        ctx.Rsp+=shift;if(inside(ctx.Rbp))ctx.Rbp+=shift;
        depth=unwind(ctx,from+shift,to+shift,shift,from,to,stack);
    }
    ++s.samples;
    if(!depth || !(session || s.all))return;
    if(waiting){++s.waited;return;}
    ++s.kept;
    const auto leaf=function_start(stack[0]);
    s.self[leaf]++;
    for(int i=1;i<depth;++i)if(const auto f=function_start(stack[i]);f!=leaf){s.callers[leaf][f]++;break;}
    DWORD64 seen[48];int n=0;
    for(int i=0;i<depth;++i){
        const auto f=function_start(stack[i]);
        if(std::find(seen,seen+n,f)!=seen+n)continue;   // recursion counts once
        seen[n++]=f;s.total[f]++;
    }
}
inline void where(DWORD64 pc,char* out,size_t size){
    HMODULE m=nullptr;wchar_t path[MAX_PATH]{};
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(pc),&m) && GetModuleFileNameW(m,path,MAX_PATH)){
        const wchar_t* name=path;for(const wchar_t* c=path;*c;++c)if(*c==L'\\' || *c==L'/')name=c+1;
        std::snprintf(out,size,"%ls+0x%llx",name,static_cast<unsigned long long>(pc-reinterpret_cast<DWORD64>(m)));
    }else std::snprintf(out,size,"0x%llx",static_cast<unsigned long long>(pc));
}
inline void print(const char* title,const std::unordered_map<DWORD64,unsigned>& counts,unsigned kept,size_t rows){
    std::vector<std::pair<DWORD64,unsigned>> v(counts.begin(),counts.end());
    std::sort(v.begin(),v.end(),[](auto a,auto b){return a.second>b.second;});
    std::fprintf(stderr,"sample %s:\n",title);
    char at[300];
    for(size_t i=0;i<v.size() && i<rows;++i){
        where(v[i].first,at,sizeof at);
        std::fprintf(stderr,"  %5.1f%% %6u %s\n",100.0*v[i].second/std::max(1u,kept),v[i].second,at);
    }
}
inline void Report();
inline void Start(){
    const char* e=std::getenv("T2KN_SAMPLE");
    if(!e)return;
    auto& s=state();
    s.all=std::strcmp(e,"all")==0;
    if(const char* f=std::getenv("T2KN_SAMPLE_FOR"))s.seconds=std::atof(f);
    DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&s.target,
                    THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,0);
    if(!s.target)return;
    {ULONG_PTR low=0,high=0;GetCurrentThreadStackLimits(&low,&high);s.stack_low=low;s.stack_high=high;}
    profile::sampling=true;
    timeBeginPeriod(1);
    s.thread=std::thread([&s]{
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
        const auto start=GetTickCount64();
        while(!s.stop.load()){
            Sleep(1);take(s);
            if(s.seconds>0 && double(GetTickCount64()-start)>=s.seconds*1000*(s.report_number+1))Report();
        }
    });
}
inline void Report(){
    auto& s=state();
    ++s.report_number;
    std::fprintf(stderr,"sample report %u (%.0f s):\n",s.report_number,s.seconds*s.report_number);
    std::fprintf(stderr,"sample: %u samples, %u %s (busy), %u waiting for the display (not counted)\n",s.samples,s.kept,s.all?"counted":"in the game step",s.waited);
    std::fprintf(stderr,"sample: GPU read-backs %u page reads, %u picture downloads\n",profile::gpu_reads.load(),profile::gpu_downloads.load());
    print("own time",s.self,s.kept,40);
    print("total time",s.total,s.kept,60);
    {   // who calls the 8 functions with the most own time
        std::vector<std::pair<DWORD64,unsigned>> v(s.self.begin(),s.self.end());
        std::sort(v.begin(),v.end(),[](auto a,auto b){return a.second>b.second;});
        char at[300];
        for(size_t i=0;i<v.size() && i<8;++i){
            where(v[i].first,at,sizeof at);std::fprintf(stderr,"sample callers of %s:\n",at);
            std::vector<std::pair<DWORD64,unsigned>> c(s.callers[v[i].first].begin(),s.callers[v[i].first].end());
            std::sort(c.begin(),c.end(),[](auto a,auto b){return a.second>b.second;});
            for(size_t j=0;j<c.size() && j<4;++j){
                where(c[j].first,at,sizeof at);
                std::fprintf(stderr,"  %5.1f%% %6u %s\n",100.0*c[j].second/std::max(1u,v[i].second),c[j].second,at);
            }
        }
    }
    std::fflush(stderr);
    s.samples=s.kept=s.waited=0;s.self.clear();s.total.clear();s.callers.clear();profile::gpu_reads=0;profile::gpu_downloads=0;
}
inline void Stop(){
    auto& s=state();
    if(!s.thread.joinable())return;
    s.stop=true;s.thread.join();
    timeEndPeriod(1);
    if(s.seconds<=0)Report();
}
}
#else
namespace sampler{inline void Start(){} inline void Stop(){}}
#endif
