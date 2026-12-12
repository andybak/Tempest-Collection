#include "music_control.h"
#include "integer_operations.h"
#include <bit>
namespace tempest2000 {
MusicVolumeResult change_music_volume(GameMemory&m,uint32_t input,uint16_t channel,bool absolute,ConditionCodes incoming){
 const auto target=channel?0x5ebau:0x5ebeu;auto value=input;bool extend=incoming.extend;
 if(absolute){if(std::bit_cast<int32_t>(value)<0)value=0;else if(std::bit_cast<int32_t>(value)>255)value=255;}
 else{
  const auto delta=uint32_t(int32_t(std::bit_cast<int16_t>(uint16_t(input))));
  const auto sum=add_long(m.read_long(target),delta);value=sum.value;extend=sum.flags.extend;
  if(std::bit_cast<int32_t>(delta)<0){if(std::bit_cast<int32_t>(value)<0)value=0;}
  else if(std::bit_cast<int32_t>(value)>255)value=255;
 }
 m.write_word(0x5eb4,1);m.write_long(target,value);
 if(!channel)m.write_word(0x52cc,uint16_t(value));
 return {value,moved_long(value,extend)};
}
ConditionCodes hold_music_volume(GameMemory&m,ConditionCodes incoming){
 const auto value=m.read_long(0x5ebe);m.write_word(0x52cc,uint16_t(value));return moved_word(uint16_t(value),incoming.extend);
}
ConditionCodes start_music_fade(GameMemory&m,bool upward,ConditionCodes incoming){
 m.write_long(0x5eb0,upward?2u:0xfffffffeu);m.write_word(0x5eb4,1);return moved_word(1,incoming.extend);
}
}
