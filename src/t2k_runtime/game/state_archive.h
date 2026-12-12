#pragma once
// Save states for the native runtime (collection, 2026-12-08). Each class that holds game state has
// `template<class A> void state(A&)`, which lists its fields once for both directions: StateWriter appends them,
// StateReader fills them back (throwing on a short or foreign archive). Only plain data goes through pod();
// pointers, caches and host objects are never archived (the runtime rebuilds its graphics after a load).
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace tempest2000 {

struct StateWriter {
    static constexpr bool loading=false;
    std::vector<uint8_t> out;
    void bytes(void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);out.insert(out.end(),b,b+n);}
    template<class T> void pod(T& v){static_assert(std::is_trivially_copyable_v<T>);bytes(&v,sizeof v);}
    template<class T> void vec(std::vector<T>& v){
        static_assert(std::is_trivially_copyable_v<T>);
        uint64_t n=v.size();pod(n);if(n)bytes(v.data(),n*sizeof(T));
    }
    // A value the archive must agree with (layout, region): written as is.
    template<class T> void same(const T& v,const char*){T copy=v;pod(copy);}
};

struct StateReader {
    static constexpr bool loading=true;
    const uint8_t* at;
    const uint8_t* end;
    StateReader(const uint8_t* data,size_t size):at(data),end(data+size){}
    void bytes(void* p,size_t n){
        if(size_t(end-at)<n)throw std::runtime_error("the state file is cut short");
        std::memcpy(p,at,n);at+=n;
    }
    template<class T> void pod(T& v){static_assert(std::is_trivially_copyable_v<T>);bytes(&v,sizeof v);}
    template<class T> void vec(std::vector<T>& v){
        static_assert(std::is_trivially_copyable_v<T>);
        uint64_t n=0;pod(n);
        if(n>size_t(end-at)/sizeof(T))throw std::runtime_error("the state file is damaged");
        v.resize(size_t(n));if(n)bytes(v.data(),size_t(n)*sizeof(T));
    }
    template<class T> void same(const T& v,const char* what){
        T read{};pod(read);
        if(std::memcmp(&read,&v,sizeof v))throw std::runtime_error(std::string("the state was saved with a different ")+what);
    }
};

}  // namespace tempest2000
