#include "module_tracker.h"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string>

namespace tempest2000 {
namespace {
constexpr GameAddress state = 0x50be, commands = 0x509e, instruments = state+28;
constexpr GameAddress channels = state+0x210, periods = state+0x310;
constexpr GameAddress delay_request = state+0x790, delay_count = state+0x791;
int16_t signed_word(uint16_t word) { return std::bit_cast<int16_t>(word); }
int8_t signed_byte(uint8_t byte) { return std::bit_cast<int8_t>(byte); }

void advance_sample_inversion(GameMemory& m,GameAddress channel) {
    const unsigned speed=m.read_byte(channel+40)>>4;
    if(!speed)return;
    const auto phase=uint8_t(m.read_byte(channel+41)+m.read_byte(state+0x2e0+speed));
    m.write_byte(channel+41,phase);
    if(!(phase&0x80))return;
    m.write_byte(channel+41,0);
    const auto loop=m.read_long(channel+12);
    const auto end=loop+2u*m.read_word(channel+16);
    auto sample=m.read_long(channel+42)+1;
    if(sample>=end)sample=loop;
    m.write_long(channel+42,sample);
    // $5082 uses (A0), the channel record, even after computing the sample in A1.
    m.write_byte(channel,uint8_t(~m.read_byte(channel)));
}

void start_note(GameMemory& m, GameAddress ch, GameAddress command) {
    m.write_long(command,m.read_long(ch+6));
    const auto words = m.read_word(ch+10);
    m.write_word(command+4,words);
    m.write_word(command+4,uint16_t(words << 1));
}

unsigned period_index(GameMemory& m,GameAddress table,uint16_t value) {
    unsigned i = 0;
    while (i < 35 && value < m.read_word(table+2*i)) ++i;
    return i;
}

void read_note(GameMemory& m,GameAddress ch,GameAddress command,uint32_t note) {
    m.write_long(ch,note);
    const unsigned sample = ((note>>24)&0xf0) | ((note>>12)&15);
    if (sample) {
        const auto slot = (sample-1)&31;
        m.write_byte(ch+51,0xff);
        m.write_byte(ch+50,uint8_t(slot));
        const auto info = instruments + 16*slot;
        for (unsigned k = 0; k < 12; k += 4)
            m.write_long(ch+6+k,m.read_long(info+k));
        m.write_word(ch+18,m.read_word(info+12));
        m.write_word(ch+22,m.read_word(info+14));
        m.write_long(ch+42,m.read_long(ch+12));
    }
    auto period = uint16_t((note>>16)&0xfff);
    if (!period) return;
    const auto effect = (note>>8)&15;
    if (effect == 3 || effect == 5) {
        const auto tuning = m.read_word(ch+18);
        const auto table = periods + uint32_t(tuning)*72;
        auto i = period_index(m,table,period);
        if ((tuning & 8) && i) --i;
        period = m.read_word(table+2*i);
        m.write_word(ch+28,period);
        m.write_byte(ch+30,0);
        if (period == m.read_word(ch+20)) m.write_word(ch+28,0);
        else if (signed_word(period) < signed_word(m.read_word(ch+20))) m.write_byte(ch+30,1);
        return;
    }
    if (effect == 9) {
        if (uint8_t(note)) m.write_byte(ch+35,uint8_t(note));
        const auto offset = uint16_t(m.read_byte(ch+35)<<7);
        const auto length = m.read_word(ch+10);
        if (signed_word(offset) < signed_word(length)) {
            m.write_word(ch+10,uint16_t(length-offset));
            m.write_long(ch+6,m.read_long(ch+6)+uint16_t(offset*2));
        } else m.write_word(ch+10,1);
    }
    if ((note & 0xff0) == 0xe50) m.write_word(ch+18,note&15);
    const auto tuning = m.read_word(ch+18);
    if (tuning) {
        unsigned i = 0;
        while (i < 37 && period < m.read_word(periods+2*i)) ++i;
        if (i == 37) i = 36;
        period = m.read_word(periods + uint32_t(tuning)*72 + 2*i);
    }
    m.write_word(ch+20,period);
    if ((note & 0xff0) == 0xed0) return;
    if (!(m.read_byte(ch+34)&4)) m.write_byte(ch+37,0);
    if (!(m.read_byte(ch+34)&64)) m.write_byte(ch+37,0);
    start_note(m,ch,command);
}

void portamento(GameMemory& m,GameAddress ch,uint8_t speed) {
    if (speed) {
        m.write_byte(ch+31,speed);
        m.write_byte(ch+3,0);
    }
    const auto target = m.read_word(ch+28);
    if (!target) return;
    const auto step = m.read_byte(ch+31);
    const bool down = m.read_byte(ch+30) != 0;
    auto period = uint16_t(m.read_word(ch+20) + (down ? -step : step));
    m.write_word(ch+20,period);
    if (down ? signed_word(target)>=signed_word(period) : signed_word(target)<=signed_word(period)) {
        period = target;
        m.write_word(ch+20,period);
        m.write_word(ch+28,0);
    }
    if (m.read_byte(ch+40)&15) {
        const auto table = periods+72*m.read_word(ch+18);
        period = m.read_word(table+2*period_index(m,table,period));
    }
    m.write_word(ch+24,period);
}

void slide_volume(GameMemory& m,GameAddress ch,uint8_t param) {
    const auto up = param>>4;
    const auto previous = m.read_word(ch+22);
    const auto next = signed_word(uint16_t(previous+(up ? up : -int(param&15))));
    const auto value = uint16_t(up ? std::min<int>(64,next) : std::max<int>(0,next));
    m.write_word(ch+22,value);
    m.write_word(ch+26,value);
}

void process_effect(GameMemory& m,GameAddress ch,unsigned effect,uint8_t param) {
    const auto tick = m.read_byte(state+1);
    const auto period = m.read_word(ch+20);
    switch (effect) {
    case 0: {
        if (!(tick%3)) m.write_word(ch+24,period);
        else {
            const auto table = periods + 72*m.read_word(ch+18);
            const unsigned steps = tick%3 == 1 ? param>>4 : param&15;
            for (unsigned i = 0; i < 37; ++i) {
                if (period >= m.read_word(table+2*i)) {
                    m.write_word(ch+24,m.read_word(table+2*(i+steps)));
                    break;
                }
            }
        }
        break;
    }
    case 1:
    case 2: {
        const auto next = signed_word(uint16_t(period + (effect==1 ? -int(param) : int(param))));
        const auto value = uint16_t(effect==1 ? std::max<int>(113,next) : std::min<int>(856,next));
        m.write_word(ch+20,value);
        m.write_word(ch+24,value);
        break;
    }
    case 3: portamento(m,ch,param); break;
    case 4:case 6:case 7: {
        const bool tremolo=effect==7;
        auto rate_depth=m.read_byte(ch+36);
        if(effect!=6 && param){
            if(param&15)rate_depth=uint8_t((rate_depth&0xf0)|(param&15));
            if(param&0xf0)rate_depth=uint8_t((rate_depth&15)|(param&0xf0));
            m.write_byte(ch+36,rate_depth);
        }
        const auto phase=m.read_byte(ch+37);
        const auto index=(phase>>2)&31;
        const auto waveform=(m.read_byte(ch+34)>>(tremolo?4:0))&3;
        unsigned magnitude=255;
        if(waveform==0)magnitude=m.read_byte(state+0x2f0+index);
        else if(waveform==1)magnitude=(phase&128)?255-index*8:index*8;
        const auto delta=int(magnitude*(rate_depth&15)>>(tremolo?6:7));
        const auto value=uint16_t(m.read_word(ch+(tremolo?22:20))+((phase&128)?-delta:delta));
        if(tremolo)m.write_word(ch+26,uint16_t(std::clamp<int>(signed_word(value),0,64)));
        else m.write_word(ch+24,value);
        m.write_byte(ch+37,uint8_t(phase+((rate_depth>>2)&0x3c)));
        if(effect==6)slide_volume(m,ch,param);
        break;
    }
    case 5:portamento(m,ch,0);slide_volume(m,ch,param);break;
    case 8: break; // Retail dispatch table selects a single RTS.
    case 9: {
        if (param) m.write_byte(ch+35,param);
        const auto offset = uint16_t(m.read_byte(ch+35)<<7);
        const auto length = m.read_word(ch+10);
        // The second offset handler uses the doubled dispatch index still in D0.
        if (signed_word(offset) < signed_word(length)) {
            m.write_word(ch+10,uint16_t(length-18));
            m.write_long(ch+6,m.read_long(ch+6)+36);
        } else m.write_word(ch+10,1);
        break;
    }
    case 10: slide_volume(m,ch,param); break;
    case 11:
        m.write_byte(state+3,uint8_t(param-1));
        m.write_byte(state+6,0);
        m.write_byte(state+7,255);
        break;
    case 12: {
        const auto value = std::min<unsigned>(64,param);
        m.write_word(ch+22,value);
        m.write_word(ch+26,value);
        break;
    }
    case 13: {
        m.write_byte(state+6,0);
        m.write_byte(state+7,255);
        const auto row = 10*(param>>4)+(param&15);
        if (row <= 63) m.write_byte(state+6,uint8_t(row));
        break;
    }
    case 14: {
        const auto value = param&15;
        switch (param>>4) {
        case 0:case 8:break;
        case 1:case 2:
            if(!tick)process_effect(m,ch,param>>4,value);
            break;
        case 3:m.write_byte(ch+40,uint8_t((m.read_byte(ch+40)&0xf0)|value));break;
        case 4:m.write_byte(ch+34,uint8_t((m.read_byte(ch+34)&0xf0)|value));break;
        case 5:m.write_byte(ch+18,value);break;
        case 6:
            if(tick)break;
            if(!value)m.write_byte(ch+39,uint8_t((m.read_word(state+14)>>4)-1));
            else {
                auto repeats=m.read_byte(ch+38);
                repeats=repeats?uint8_t(repeats-1):uint8_t(value);
                m.write_byte(ch+38,repeats);
                if(repeats){
                    m.write_byte(state+6,m.read_byte(ch+39));
                    m.write_byte(state+5,255);
                }
            }
            break;
        case 7:m.write_byte(ch+34,uint8_t((m.read_byte(ch+34)&15)|(value<<4)));break;
        case 10:if(!tick)slide_volume(m,ch,uint8_t(value<<4));break;
        case 11:if(!tick)slide_volume(m,ch,value);break;
        case 12:if(tick==value){m.write_word(ch+22,0);m.write_word(ch+26,0);}break;
        case 14:if(!tick && !m.read_byte(delay_count))m.write_byte(delay_request,uint8_t(value+1));break;
        case 9:
            if (value && (tick || !(m.read_word(ch)&0xfff)) && tick%value==0)
                start_note(m,ch,commands+m.read_word(ch+32));
            break;
        case 13:
            if (tick==value && m.read_word(ch))
                start_note(m,ch,commands+m.read_word(ch+32));
            break;
        case 15:
            if (!tick) {
                m.write_byte(ch+40,uint8_t((m.read_byte(ch+40)&15)|(value<<4)));
                if(value)advance_sample_inversion(m,ch);
            }
            break;
        default: throw std::runtime_error("Unreconstructed tracker extended effect "+std::to_string(param>>4));
        }
        break;
    }
    case 15:
        if (param&31) {
            m.write_byte(state+2,param&31);
            m.write_byte(state+1,0);
        }
        break;
    default: throw std::runtime_error("Unreconstructed tracker effect");
    }
}
}

void apply_tracker_channel_effect(GameMemory& m,GameAddress channel) {
    const auto command=m.read_word(channel+2);
    process_effect(m,channel,(command>>8)&15,uint8_t(command));
}

void initialize_module_tracker(GameMemory& m,GameAddress module) {
    const bool standard = m.read_long(module+1080) == 0x4d2e4b2e;
    const unsigned count = standard ? 31 : 15;
    const auto order = module + (standard ? 952 : 472);
    const auto patterns = module + (standard ? 1084 : 600);
    m.write_long(state+16,module);
    m.write_long(state+20,order);
    m.write_long(state+24,patterns);
    m.write_long(state+8,patterns+1024*m.read_byte(order));
    m.write_long(state+12,0);
    m.write_byte(state,m.read_byte(order-2));
    int highest = 0;
    for (unsigned i = 0; i < 128; ++i)
        highest = std::max<int>(highest,signed_byte(m.read_byte(order+i)));
    m.write_byte(state+2,6);
    m.write_byte(state+1,0);
    m.write_byte(state+3,0);
    for (unsigned i = 0; i < 32; i += 4) m.write_long(commands+i,0);
    for (unsigned i = 0; i < 208; i += 4) m.write_long(channels+i,0);
    for (unsigned i = 1; i < 4; ++i) m.write_word(channels+52*i+32,uint16_t(8*i));
    for (unsigned i = 0; i < 31; ++i) {
        const auto slot = instruments+16*i;
        m.write_long(slot,0x48d4);
        m.write_word(slot+4,1);
        m.write_long(slot+6,0x48d4);
        m.write_word(slot+10,2);
        m.write_long(slot+12,0);
    }
    // The original initializer splits its two passes with a MOVEM at $4812.
    m.write_long(0x48a0,0xffff);m.write_long(0x48a4,highest);
    m.write_long(0x48c0,module+20);m.write_long(0x48c4,order+128);m.write_long(0x48c8,patterns);
    auto samples = patterns+1024*(highest+1);
    for (unsigned i = 0; i < count; ++i) {
        const auto header = module+20+30*i;
        const auto slot = instruments+16*i;
        const auto length = uint32_t(m.read_word(header+22))*2;
        auto repeat = uint32_t(m.read_word(header+26));
        auto loop = uint32_t(m.read_word(header+28));
        auto end = length;
        if (repeat) {
            if (repeat+loop <= length/2) repeat *= 2;
            loop *= 2;
            end = repeat+loop;
            if (end > length) {
                loop = length-repeat;
                end = length;
            }
        } else loop *= 2;
        m.write_long(slot,samples);
        m.write_word(slot+4,uint16_t(end>>1));
        m.write_long(slot+6,samples+repeat);
        m.write_word(slot+10,uint16_t(loop>>1));
        m.write_word(slot+12,m.read_byte(header+24));
        m.write_word(slot+14,m.read_byte(header+25));
        samples += length;
    }
}

void advance_module_tracker(GameMemory& m) {
    const auto tick = uint8_t(m.read_byte(state+1)+1);
    const bool new_row = signed_byte(tick) >= signed_byte(m.read_byte(state+2));
    if (new_row) {
        m.write_byte(state+1,0);
        const auto offset = m.read_long(state+12);
        m.write_long(state+12,offset+16);
        if (!m.read_byte(delay_count)) {
            const auto row = m.read_long(state+8)+offset;
            for (unsigned i = 0; i < 4; ++i)
                read_note(m,channels+52*i,commands+8*i,m.read_long(row+4*i));
        }
        if (m.read_byte(delay_request)) {
            m.write_byte(delay_count,m.read_byte(delay_request));
            m.write_byte(delay_request,0);
        }
        if (m.read_byte(delay_count)) {
            const auto remaining = uint8_t(m.read_byte(delay_count)-1);
            m.write_byte(delay_count,remaining);
            if (remaining) m.write_long(state+12,m.read_long(state+12)-16);
        }
    } else m.write_byte(state+1,tick);
    for (unsigned i = 0; i < 4; ++i) {
        const auto ch = channels+52*i;
        advance_sample_inversion(m,ch);
        m.write_long(ch+24,m.read_long(ch+20));
        const auto command = m.read_word(ch+2)&0xfff;
        const auto effect = command>>8;
        if (command && m.read_byte((new_row ? 0x4bc6 : 0x4bd6)+effect))
            apply_tracker_channel_effect(m,ch);
        m.write_word(ch+26,uint16_t(m.read_word(state+0x20e)*m.read_word(ch+26)));
    }
    if (m.read_byte(state+5)) {
        m.write_byte(state+5,0);
        m.write_long(state+12,uint32_t(m.read_byte(state+6))<<4);
        m.write_word(state+6,0);
    }
    if (std::bit_cast<int32_t>(m.read_long(state+12)) >= 1024 || m.read_byte(state+7)) {
        const auto row = m.read_byte(state+6);
        m.write_long(state+12,uint32_t(row)<<4);
        auto order = uint8_t(m.read_byte(state+3)+1);
        if (signed_byte(order)>=signed_byte(m.read_byte(state))) order=0;
        m.write_byte(state+3,order);
        // MOVE.B to D0 retains the upper byte of the preceding row offset.
        const auto high = (uint32_t(row)<<4)&0xff00;
        const auto pattern = high | m.read_byte(m.read_long(state+20)+(high|order));
        m.write_long(state+8,m.read_long(state+24)+1024*pattern);
        m.write_byte(state+6,0);
        m.write_byte(state+7,0);
    }
}
}
