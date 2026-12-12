#include "display_list.h"
#include <bit>
#include <stdexcept>
namespace tempest2000 {
DisplayListResult append_bitmap_object(GameMemory&m,GameAddress dest,GameAddress link,
 GameAddress data,const std::array<uint16_t,6>& f){
 if(dest&31u)dest=(dest&0xffffe0u)+32;
 const auto next=link+32;auto out=dest;
 const auto first=((data&0xfffffff8u)<<8)|(((next<<5)>>16)&0xffffu);
 m.write_long(out,first);out+=4;
 const auto height=std::rotr(uint32_t(f[4]),2);
 m.write_word(out,uint16_t(((next<<5)&0xff00u)|height));out+=2;
 m.write_word(out,uint16_t((uint32_t(f[1])<<3)|(height>>16)));out+=2;
 m.write_word(out,0);out+=2;
 const auto width=std::rotr(uint32_t(f[3]),4);
 m.write_word(out,uint16_t((width&0x7fffu)|(uint32_t(f[2])<<7)));out+=2;
 m.write_word(out,uint16_t((width>>16)|(uint32_t(f[3])<<2)));out+=2;
 const auto last=uint16_t(std::rotr(f[5],4)|f[0]);
 m.write_word(out,uint16_t(last|0x8000u));out+=2;
 auto flags=moved_word(uint16_t(last|0x8000u),bool(f[3]&0x4000u));
 return {out+16,next,flags};
}
DisplayListResult append_display_stops(GameMemory&m,GameAddress dest,GameAddress link,ConditionCodes flags){
 for(unsigned i=0;i<16;++i){m.write_long(dest,0);m.write_long(dest+4,4);dest+=8;}
 return {dest,link,moved_long(4,flags.extend)};
}
DisplayListResult build_display_list(GameMemory&m,ConditionCodes flags){
 auto dest=m.read_long(0xef92),link=m.read_long(0xef96);
 if(m.read_word(0xdffc))return append_display_stops(m,dest,link,flags);
 const auto count=uint32_t(m.read_word(0xdb78))+1;
 if(count>13)throw std::runtime_error("Unvalidated display record count");
 for(uint32_t i=0;i<count;++i){
  const auto object=0xdb7au+i*64;
  const auto mode=m.read_word(object+12);if(mode&0x8000u)continue;
  if(mode)throw std::runtime_error("Unreconstructed display object mode");
  const auto type=m.read_word(object+14);
  if(type>=9)throw std::runtime_error("Unvalidated display object type");
  const auto table=0x81595eu+type*8;
  const std::array<uint16_t,6> f={uint16_t(m.read_word(object)&0xfffu),uint16_t(m.read_word(object+4)&0xfffeu),m.read_word(table+6),m.read_word(table),m.read_word(table+2),m.read_word(table+4)};
  auto result=append_bitmap_object(m,dest,link,m.read_long(object+16),f);dest=result.destination;link=result.link_cursor;flags=result.flags;
  const auto fixup=m.read_word(object+20);
  if(!(fixup&0x8000u)){
   if(fixup>1)throw std::runtime_error("Unreconstructed display postfixup");
   const auto at=dest-32+10;const auto mask=uint8_t(fixup?128:64);
   m.write_byte(at,uint8_t(m.read_byte(at)|mask));
  }
 }
 return append_display_stops(m,dest,link,flags);
}
FramePublication publish_frame_buffers(GameMemory&m,ConditionCodes flags){
 bool swapped=false;
 if(m.read_word(0xe368)&&m.read_word(0xe366)){
  const auto previous=m.read_long(0x7fac);
  m.write_long(0x7fac,m.read_long(0x7fb0));m.write_long(0x7fb0,previous);
  m.write_word(0xe368,0);m.write_word(0xe366,0);swapped=true;
 }
 const auto list=m.read_long(0xef96);const auto mode=m.read_word(0xe36a);
 flags=moved_word(mode,flags.extend);
 if(mode&0x8000u)return {list,swapped,flags};
 const auto screen=m.read_long(0x7fac)&0xfffffff8u;
 const auto head=(m.read_long(list)&0x7ffu)|(screen<<8);
 m.write_long(list,head);
 return {list+32,swapped,moved_long(head,bool(screen&0x01000000u))};
}
FramePublication prepare_frame_display(GameMemory&m,ConditionCodes flags){
 const auto source=m.read_long(0xef92),dest=m.read_long(0xef96);
 for(unsigned word=0;word<49;++word)m.write_long(dest+word*4,m.read_long(source+word*4));
 const auto built=build_display_list(m,flags);
 return publish_frame_buffers(m,built.flags);
}

DisplayListResult initialize_display_lists(GameMemory&m){
 constexpr GameAddress first=0xeb20,second=0xeda0;
 m.write_long(first,0);m.write_long(first+4,4);m.write_long(0xef9a,first+32);
 const auto start=m.read_word(0x18d32),end=m.read_word(0x18d34);
 const uint16_t above=uint16_t((uint32_t(start)<<3)|3u|0x4000u),below=uint16_t((uint32_t(end)<<3)|3u|0x8000u);
 auto out=first+32;const auto stop=first<<5;
 for(auto condition:{above,below}){m.write_word(out,0);m.write_word(out+2,uint16_t(stop>>16));m.write_word(out+4,uint16_t(stop));m.write_word(out+6,condition);out+=8;}
 m.write_long(0xef96,out);
 const auto flags=moved_long(4,bool(end&0x2000u));
 append_display_stops(m,out,0,flags);
 m.write_long(0xef92,second);
 return append_display_stops(m,second,0,flags);
}

}



