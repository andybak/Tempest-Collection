#pragma once
#include "object_scanout.h"
#include <algorithm>

namespace tempest2000 {
inline const auto& palette(){
    static const auto table=[]{
        std::array<uint32_t,65536> t{};
        for(unsigned i=0;i<t.size();++i){
            const auto v=decode_jaguar_colour(uint16_t(i));
            t[i]=(v.red<<16)|(v.green<<8)|v.blue;
        }
        return t;
    }();
    return table;
}
inline uint32_t add(uint32_t a,uint32_t b){
    return (std::min(255u,(a>>16)+(b>>16))<<16)|
        (std::min(255u,((a>>8)&255)+((b>>8)&255))<<8)|std::min(255u,(a&255)+(b&255));
}
}
