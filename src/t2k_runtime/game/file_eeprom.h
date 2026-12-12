#pragma once
#include "cartridge_settings.h"
#include <array>
#include <filesystem>

namespace tempest2000 {
// The file contains the 64 cartridge words in big-endian order.
class FileEeprom final : public CartridgeEeprom {
public:
    explicit FileEeprom(std::filesystem::path file);
    uint16_t read(unsigned address) override;
    void write(unsigned address,uint16_t value) override;
    void finish_write() override;
private:
    std::filesystem::path file_;
    std::array<uint16_t,64> words_{};
    bool dirty_=false;
};
}
