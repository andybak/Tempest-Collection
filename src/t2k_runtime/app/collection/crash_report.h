#pragma once
// (collection) A crash writes what and where to stderr (= userdata\logs\t2k_native.log from the launcher) before the
// process dies: the exception, the faulting address as module+offset and the call chain, also for a C++ exception
// nobody caught (std::terminate). For crashes that happen only elsewhere (the Steam Deck: the bonus round failed
// after a score, 2026-12-08); the offsets are read against build\t2k_native.pdb (llvm-symbolizer --obj=... 0x...).
#ifdef _WIN32
#include <windows.h>
#include <cstdio>
#include <exception>
#include <cstdlib>

namespace crash_report {
inline void where(DWORD64 pc,char* out,size_t size){
    HMODULE m=nullptr;wchar_t path[MAX_PATH]{};
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(pc),&m) && GetModuleFileNameW(m,path,MAX_PATH)){
        const wchar_t* name=path;for(const wchar_t* c=path;*c;++c)if(*c==L'\\' || *c==L'/')name=c+1;
        std::snprintf(out,size,"%ls+0x%llx",name,static_cast<unsigned long long>(pc-reinterpret_cast<DWORD64>(m)));
    }else std::snprintf(out,size,"0x%llx",static_cast<unsigned long long>(pc));
}
inline void stack(CONTEXT ctx){
    char at[300];
    for(int depth=0;depth<32 && ctx.Rip;++depth){
        where(ctx.Rip,at,sizeof at);std::fprintf(stderr,"  %2d %s\n",depth,at);
        DWORD64 base=0;
        if(auto* fe=RtlLookupFunctionEntry(ctx.Rip,&base,nullptr)){
            void* data=nullptr;DWORD64 frame=0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,ctx.Rip,fe,&ctx,&data,&frame,nullptr);
        }else{
            if(!ctx.Rsp)break;
            ctx.Rip=*reinterpret_cast<DWORD64*>(ctx.Rsp);ctx.Rsp+=8;
        }
    }
    std::fflush(stderr);
}
inline LONG WINAPI on_exception(EXCEPTION_POINTERS* e){
    static volatile LONG once=0;
    if(InterlockedExchange(&once,1))return EXCEPTION_CONTINUE_SEARCH;
    const auto* r=e->ExceptionRecord;char at[300];
    where(reinterpret_cast<DWORD64>(r->ExceptionAddress),at,sizeof at);
    std::fprintf(stderr,"CRASH: exception 0x%08lx at %s (thread %lu)\n",r->ExceptionCode,at,GetCurrentThreadId());
    if(r->ExceptionCode==EXCEPTION_ACCESS_VIOLATION && r->NumberParameters>=2)
        std::fprintf(stderr,"  %s address 0x%llx\n",r->ExceptionInformation[0]==0?"reading":r->ExceptionInformation[0]==1?"writing":"executing",
                     static_cast<unsigned long long>(r->ExceptionInformation[1]));
    stack(*e->ContextRecord);
    return EXCEPTION_CONTINUE_SEARCH;
}
inline void Install(){
    SetUnhandledExceptionFilter(on_exception);
    std::set_terminate([]{
        const char* what="(not a std::exception)";
        try{if(auto p=std::current_exception())std::rethrow_exception(p);else what="(no exception: terminate called)";}
        catch(const std::exception& x){std::fprintf(stderr,"CRASH: uncaught exception: %s\n",x.what());what=nullptr;}
        catch(...){}
        if(what)std::fprintf(stderr,"CRASH: uncaught exception %s\n",what);
        CONTEXT ctx{};RtlCaptureContext(&ctx);stack(ctx);
        std::abort();
    });
}
}
#else
namespace crash_report{inline void Install(){}}
#endif
