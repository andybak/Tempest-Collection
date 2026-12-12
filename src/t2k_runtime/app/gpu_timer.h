#pragma once
// (collection) T2KN_GPU_TIMES=1 (tests / the Deck): Direct3D 11 timestamp queries around the renderer's stages; every
// 2 s stderr (userdata\logs\t2k_native.log from the launcher) gets the GPU milliseconds a presented picture spent in
// each, and how often each ran. Inclusive per kind (scan includes the page resolves it does; present = SDL's batched
// drawing of the window + the CRT passes it queued + Present). Off: one branch per call.
#ifdef _WIN32
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string_view>
#include <vector>

namespace gpu_timer {
// crt_trails / crt_glow / crt_main: inside crt (CRT++ trail passes, the halation levels, the CRT pass + pre-passes)
enum Kind{clone,clear,erase,draw,text,scan,special,feedback,crt,crt_trails,crt_glow,crt_main,present,count};
inline const char* const names[count]={"clone","clear","erase","draw","text","scan","special","feedback","crt","crt_trails","crt_glow","crt_main","present"};
using Query=Microsoft::WRL::ComPtr<ID3D11Query>;
struct Span{int kind;Query a,b;};
struct Frame{Query disjoint;std::vector<Span> spans;};
struct State{
    bool on=std::getenv("T2KN_GPU_TIMES")!=nullptr;
    // T2KN_GPU_TIMES=sync: each outermost stage starts on an idle GPU and goes in one batch, so a span holds only its
    // own work (no waits for the CPU or vsync). Slows the game: compare the kinds, not the frame rate.
    bool sync=on && std::string_view(std::getenv("T2KN_GPU_TIMES"))=="sync";
    int open_scopes=0;Query idle;
    ID3D11Device* device=nullptr;ID3D11DeviceContext* context=nullptr;
    bool open=false;Frame frame;std::deque<Frame> pending;std::vector<Query> pool;
    std::array<int,count> depth{};
    std::array<double,count> ms{};std::array<unsigned,count> calls{};unsigned frames=0,lost=0;
    std::chrono::steady_clock::time_point since=std::chrono::steady_clock::now();
};
inline State& state(){static State s;return s;}
inline void Init(ID3D11Device* device){
    auto& s=state();if(!s.on || !device || s.device)return;
    s.device=device;device->GetImmediateContext(&s.context);   // keeps a reference: the device outlives the timer's use
}
inline Query take(D3D11_QUERY type){
    auto& s=state();Query q;
    if(type==D3D11_QUERY_TIMESTAMP && !s.pool.empty()){q=std::move(s.pool.back());s.pool.pop_back();return q;}
    D3D11_QUERY_DESC d{type,0};s.device->CreateQuery(&d,&q);return q;
}
inline bool Begin(int kind,Query& a){
    auto& s=state();if(!s.device || s.depth[kind]++)return false;
    if(!s.open){s.frame.disjoint=take(D3D11_QUERY_TIMESTAMP_DISJOINT);if(!s.frame.disjoint)return false;s.context->Begin(s.frame.disjoint.Get());s.open=true;}
    if(s.sync && !s.open_scopes){
        if(!s.idle){D3D11_QUERY_DESC d{D3D11_QUERY_EVENT,0};s.device->CreateQuery(&d,&s.idle);}
        if(s.idle){s.context->End(s.idle.Get());BOOL done=FALSE;while(s.context->GetData(s.idle.Get(),&done,sizeof done,0)==S_FALSE){}}
    }
    a=take(D3D11_QUERY_TIMESTAMP);if(!a)return false;s.context->End(a.Get());++s.open_scopes;return true;
}
inline void End(int kind,Query& a){
    auto& s=state();
    if(!a)return;
    --s.open_scopes;
    auto b=take(D3D11_QUERY_TIMESTAMP);if(!b)return;s.context->End(b.Get());
    if(s.sync && !s.open_scopes)s.context->Flush();
    s.frame.spans.push_back({kind,std::move(a),std::move(b)});
}
struct Scope{
    int kind;Query a;bool active=false;
    explicit Scope(int k):kind(k){if(state().on)active=Begin(k,a);}
    ~Scope(){if(!state().on || !state().device)return;if(active)End(kind,a);--state().depth[kind];}
};
// After each Present: closes the picture's queries and reads the finished ones (never waits).
inline void EndFrame(){
    auto& s=state();if(!s.device)return;
    if(s.open){s.context->End(s.frame.disjoint.Get());s.pending.push_back(std::move(s.frame));s.frame={};s.open=false;}
    while(!s.pending.empty()){
        auto& f=s.pending.front();D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
        if(s.context->GetData(f.disjoint.Get(),&dj,sizeof dj,D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK){
            if(s.pending.size()<8)break;
            s.pending.pop_front();++s.lost;continue;
        }
        bool ok=!dj.Disjoint && dj.Frequency;
        for(auto& sp:f.spans){
            UINT64 t0=0,t1=0;
            if(s.context->GetData(sp.a.Get(),&t0,sizeof t0,0)!=S_OK || s.context->GetData(sp.b.Get(),&t1,sizeof t1,0)!=S_OK)ok=false;
            else if(ok){s.ms[sp.kind]+=double(t1-t0)*1000./double(dj.Frequency);++s.calls[sp.kind];}
            s.pool.push_back(std::move(sp.a));s.pool.push_back(std::move(sp.b));
        }
        if(ok)++s.frames;else ++s.lost;
        s.pending.pop_front();
    }
    const auto now=std::chrono::steady_clock::now();
    if(now-s.since<std::chrono::seconds(2) || !s.frames)return;
    const double secs=std::chrono::duration<double>(now-s.since).count();
    double sum=0;for(double v:s.ms)sum+=v;
    std::fprintf(stderr,"gpu ms a picture (%.0f pictures/s, %u lost): total %.2f |",s.frames/secs,s.lost,sum/s.frames);
    for(int k=0;k<count;++k)if(s.calls[k])std::fprintf(stderr," %s %.2f (x%.1f)",names[k],s.ms[k]/s.frames,double(s.calls[k])/s.frames);
    std::fprintf(stderr,"\n");
    s.ms={};s.calls={};s.frames=s.lost=0;s.since=now;
}
}
#define GPU_TIME_CAT2(a,b) a##b
#define GPU_TIME_CAT(a,b) GPU_TIME_CAT2(a,b)
#define GPU_TIME(kind) gpu_timer::Scope GPU_TIME_CAT(gpu_time_scope_,__LINE__)(gpu_timer::kind)
#else
#define GPU_TIME(kind)
#endif
