#include "game_memory.h"
#include "native_buffers.h"

#include <algorithm>
#include <sstream>

namespace tempest2000 {
namespace {
[[noreturn]] void bad_access(GameAddress address, uint32_t size, const char* operation) {
    std::ostringstream message;
    message << "Unresolved game memory " << operation << " at $" << std::hex
            << address << " (" << std::dec << size << " bytes)";
    throw std::runtime_error(message.str());
}
void require_alignment(GameAddress address, uint32_t size) {
    if (size > 1 && (address & 1)) bad_access(address, size, "alignment");
}
}

GameMemory::GameMemory(std::span<const uint8_t> cartridge)
    : ram_(ram_size), dsp_ram_(dsp_ram_size), gpu_ram_(gpu_ram_size), cartridge_(cartridge) {
    if (cartridge.size() > 0x200000) throw std::invalid_argument("Unsupported cartridge size");
}

std::span<const uint8_t> GameMemory::readable(GameAddress address, uint32_t size) const {
    const auto bus = address & 0xffffffu;
    if(native_buffers && native_buffers->queued_at(bus,size))native_buffers->finish_queued(*this);
    if(native_buffers && !scanout_read && ((bus<0x169000 && uint64_t(bus)+size>0x100000) || (bus<0x84800 && uint64_t(bus)+size>0x50000)))
        native_buffers->readable(*this,bus,size);
    if (bus < ram_size && size <= ram_size - bus)
        return std::span<const uint8_t>(ram_).subspan(bus, size);
    if(bus>=dsp_ram_base && bus-dsp_ram_base<dsp_ram_size && size<=dsp_ram_size-(bus-dsp_ram_base))
        return std::span<const uint8_t>(dsp_ram_).subspan(bus-dsp_ram_base,size);
    if(bus>=gpu_ram_base && bus-gpu_ram_base<gpu_ram_size && size<=gpu_ram_size-(bus-gpu_ram_base))
        return std::span<const uint8_t>(gpu_ram_).subspan(bus-gpu_ram_base,size);
    if (bus >= cartridge_base) {
        const auto offset = bus - cartridge_base;
        if (offset <= cartridge_.size() && size <= cartridge_.size() - offset)
            return cartridge_.subspan(offset, size);
    }
    bad_access(address, size, "read");
}

std::span<uint8_t> GameMemory::writable(GameAddress address, uint32_t size) {
    const auto bus = address & 0xffffffu;
    if(native_buffers && native_buffers->queued_at(bus,size))native_buffers->finish_queued(*this);
    if (bus < ram_size && size <= ram_size - bus)
        return std::span<uint8_t>(ram_).subspan(bus, size);
    if(bus>=dsp_ram_base && bus-dsp_ram_base<dsp_ram_size && size<=dsp_ram_size-(bus-dsp_ram_base))
        return std::span<uint8_t>(dsp_ram_).subspan(bus-dsp_ram_base,size);
    if(bus>=gpu_ram_base && bus-gpu_ram_base<gpu_ram_size && size<=gpu_ram_size-(bus-gpu_ram_base))
        return std::span<uint8_t>(gpu_ram_).subspan(bus-gpu_ram_base,size);
    bad_access(address, size, "write");
}

uint8_t GameMemory::read_byte(GameAddress address) const { return readable(address, 1)[0]; }
uint16_t GameMemory::read_word(GameAddress address) const {
    require_alignment(address, 2);
    const auto bytes = readable(address, 2);
    return uint16_t(uint16_t(bytes[0]) << 8 | bytes[1]);
}
uint32_t GameMemory::read_long(GameAddress address) const {
    require_alignment(address, 4);
    const auto bytes = readable(address, 4);
    return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16
         | uint32_t(bytes[2]) << 8 | bytes[3];
}
void GameMemory::begin_write_audit() { writes_.clear(); auditing_ = true; }
void GameMemory::anchor_hud(unsigned x,unsigned y,unsigned width,unsigned height,int8_t corner){
    if(x>=384 || y>=48)return;
    for(unsigned row=y;row<std::min(y+height,48u);++row)
        std::fill_n(hud_anchors.begin()+row*384+x,std::min(width,384-x),corner);
}
void GameMemory::forget_hud(GameAddress a,uint32_t size){
    if(!size || a>=hud_sheet+2*hud_anchors.size() || uint64_t(a)+size<=hud_sheet)return;
    const auto first=(std::max(a,hud_sheet)-hud_sheet)/2;
    const auto end=(std::min<uint64_t>(uint64_t(a)+size,hud_sheet+2*hud_anchors.size())-hud_sheet+1)/2;
    std::fill(hud_anchors.begin()+first,hud_anchors.begin()+end,0);
}
void GameMemory::record_write(GameAddress address, uint32_t size) {
    forget_hud(address,size);
    if(native_buffers)native_buffers->written(address,size);
    if (auditing_) writes_.push_back({address & 0xffffffu, size});
}
void GameMemory::write_byte(GameAddress address, uint8_t value) {
    if(native_buffers)native_buffers->readable(*this,address&~1u,2);
    writable(address, 1)[0] = value; record_write(address, 1);
}
void GameMemory::write_word(GameAddress address, uint16_t value) {
    require_alignment(address, 2);
    auto bytes = writable(address, 2);
    bytes[0] = uint8_t(value >> 8); bytes[1] = uint8_t(value);
    record_write(address, 2);
}
void GameMemory::write_long(GameAddress address, uint32_t value) {
    require_alignment(address, 4);
    auto bytes = writable(address, 4);
    bytes[0] = uint8_t(value >> 24); bytes[1] = uint8_t(value >> 16);
    bytes[2] = uint8_t(value >> 8); bytes[3] = uint8_t(value);
    record_write(address, 4);
}
void GameMemory::clear_ram_longs(GameAddress address,uint32_t count){
    require_alignment(address,4);
    if(address>=ram_size || count>(ram_size-address)/4)bad_access(address,count,"RAM clear");
    std::fill_n(ram_.data()+address,count*4,uint8_t(0));
    forget_hud(address,count*4);
    if(native_buffers)native_buffers->written(address,count*4);
    if(auditing_)for(unsigned i=0;i<count;++i)writes_.push_back({address+4*i,4});
}
void GameMemory::restore_ram(GameAddress address, std::span<const uint8_t> bytes) {
    const auto bus=address&0xffffffu;
    if(bus>=ram_size || bytes.size()>ram_size-bus)bad_access(address,uint32_t(bytes.size()),"RAM restore");
    restore_region(address,bytes);
}
void GameMemory::restore_region(GameAddress address,std::span<const uint8_t> bytes) {
    auto destination = writable(address, uint32_t(bytes.size()));
    std::copy(bytes.begin(), bytes.end(), destination.begin());
    forget_hud(address,uint32_t(bytes.size()));
    if(native_buffers)native_buffers->written(address,uint32_t(bytes.size()));
}
std::span<const uint8_t> GameMemory::region_bytes(GameAddress address,uint32_t size) const {
    return readable(address,size);
}
std::span<const uint8_t> GameMemory::ram_bytes(GameAddress address, uint32_t size) const {
    const auto bus = address & 0xffffffu;
    if (bus >= ram_size || size > ram_size - bus) bad_access(address, size, "RAM view");
    return readable(bus,size);
}

} // namespace tempest2000
