#include "controller_input.h"
#include "integer_operations.h"
#include <stdexcept>
namespace tempest2000 {
RotarySample increase_rotary_sensitivity(GameMemory&m,GameAddress sensitivity,ConditionCodes flags){
 const auto value=m.read_long(sensitivity);auto compared=subtract_long(value,0x5000).flags;compared.extend=flags.extend;
 if(!signed_less(compared))return {value,compared};
 const auto next=add_long(value,0x1000);m.write_long(sensitivity,next.value);return {next.value,moved_long(next.value,next.flags.extend)};
}
RotarySample decrease_rotary_sensitivity(GameMemory&m,GameAddress sensitivity,ConditionCodes flags){
 const auto value=m.read_long(sensitivity);auto compared=subtract_long(value,0x2000).flags;compared.extend=flags.extend;
 if(value==0x2000)return {0,compared};
 const auto next=subtract_long(value,0x200);m.write_long(sensitivity,next.value);return {0,next.flags};
}
RotarySample decode_rotary_phase(GameMemory&m,GameAddress previous,GameAddress sensitivity,uint32_t input,ConditionCodes flags){
 const auto phase=uint16_t((input>>6)&3u),last=m.read_word(previous);
 if(last==phase)return decrease_rotary_sensitivity(m,sensitivity,flags);
 m.write_word(previous,phase);
 unsigned index=0;for(;index<4;++index)if(m.read_byte(0x8110cd+index)==uint8_t(last))break;
 if(index==4||last>255)throw std::runtime_error("Unvalidated previous rotary phase");
 const auto right=(index+3)&3u;
 if(m.read_byte(0x8110cd+right)==phase){flags.extend=index==0;return increase_rotary_sensitivity(m,sensitivity,flags);}
 const auto left=(right+2)&3u;
 flags.extend=false;
 if(m.read_byte(0x8110cd+left)==phase){const auto changed=increase_rotary_sensitivity(m,sensitivity,flags);const auto negated=subtract_long(0,changed.movement);return {negated.value,negated.flags};}
 return {0,moved_long(0,false)};
}
}
