#pragma once
// (collection) The shaders are compiled at run time. Under Proton (Steam Deck, Linux) d3dcompiler_47 is Wine's own
// HLSL compiler, which miscompiles some of them: the bonus round's cloud plane drew only its edge rows and the rings
// faded (owner, 2026-12-08; Deck only, never on Windows - DXVK with Microsoft's compiler drew them right). So the
// collection ships Microsoft's redistributable d3dcompiler_47.dll (Windows SDK Redist\D3D\x64) renamed
// t2k_d3dcompiler.dll beside the exe - under its own name Wine cannot swap in its builtin - and loads that first,
// falling back to the system's. T2KN_SYSTEM_COMPILER=1: the system's (tests).
#include <d3dcompiler.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace t2k_shaders {
inline pD3DCompile compiler(){
    static const pD3DCompile chosen=[]()->pD3DCompile{
        if(!std::getenv("T2KN_SYSTEM_COMPILER")){
            wchar_t path[MAX_PATH]{};
            const DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
            if(n && n<MAX_PATH){
                std::wstring dll(path);dll.resize(dll.find_last_of(L"\\/")+1);dll+=L"t2k_d3dcompiler.dll";
                if(HMODULE m=LoadLibraryW(dll.c_str()))
                    if(auto f=reinterpret_cast<pD3DCompile>(reinterpret_cast<void*>(GetProcAddress(m,"D3DCompile")))){
                        std::fprintf(stderr,"shaders: compiled by t2k_d3dcompiler.dll\n");return f;
                    }
            }
        }
        std::fprintf(stderr,"shaders: compiled by the system's d3dcompiler_47\n");
        return &::D3DCompile;
    }();
    return chosen;
}
}
#define D3DCompile(...) t2k_shaders::compiler()(__VA_ARGS__)
