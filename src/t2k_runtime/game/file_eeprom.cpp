#include "file_eeprom.h"
#include <fstream>
#include <utility>

namespace tempest2000 {
FileEeprom::FileEeprom(std::filesystem::path file):file_(std::move(file)) {
    words_.fill(0xffff);
    if(!std::filesystem::exists(file_))return;
    std::ifstream input(file_,std::ios::binary);
    for(auto& word:words_){
        const int high=input.get(),low=input.get();
        if(low==EOF)throw std::runtime_error("Cannot read a complete 128-byte cartridge save");
        word=uint16_t((high<<8)|low);
    }
    if(input.get()!=EOF || input.bad())throw std::runtime_error("Invalid cartridge save length or read failure");
}
uint16_t FileEeprom::read(unsigned address) {return words_.at(address);}
void FileEeprom::write(unsigned address,uint16_t value) {
    auto& old=words_.at(address);
    if(old!=value){old=value;dirty_=true;}
}
void FileEeprom::finish_write() {
    if(!dirty_)return;
    // Reserve a sibling directory so simultaneous writers always have distinct
    // staging files. Readers see either the old save or the completed new one.
    if(!file_.parent_path().empty())std::filesystem::create_directories(file_.parent_path());
    std::filesystem::path staging;
    for(unsigned n=0;;++n){
        staging=file_;staging+=".pending."+std::to_string(n);
        if(std::filesystem::create_directory(staging))break;
    }
    const auto staged=staging/"cartridge";
    try{
        std::ofstream out(staged,std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        for(const auto word:words_){out.put(char(word>>8));out.put(char(word&255));}
        out.close();
        std::filesystem::rename(staged,file_);
        dirty_=false;
    }catch(...){
        std::error_code ignored;std::filesystem::remove(staged,ignored);std::filesystem::remove(staging,ignored);
        throw;
    }
    std::filesystem::remove(staging);
}
}
