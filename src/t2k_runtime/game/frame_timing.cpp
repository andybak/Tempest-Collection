#include "frame_timing.h"
#include "integer_operations.h"
#include <bit>
namespace tempest2000 {
MusicTickRequest advance_frame_music_gate(GameMemory&m,ConditionCodes flags){
 if(!m.read_word(0x18d36)){
  const auto next=add_word(m.read_word(0xea82),1);m.write_word(0xea82,next.value);flags=next.flags;
  const auto compare=[&](uint16_t value){auto result=subtract_word(next.value,value).flags;result.extend=flags.extend;return result;};
  flags=compare(4);
  if(std::bit_cast<int16_t>(uint16_t(next.value))>4){
   flags=compare(6);if(next.value!=6)return {false,flags};
   m.write_word(0xea82,0);
  }
 }
 const auto stopped=m.read_word(0xea30);
 return {stopped==0,moved_word(stopped,flags.extend)};
}
}
