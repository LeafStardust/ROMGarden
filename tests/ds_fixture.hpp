#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

// Original header and two ARM self-loops. No vendor logo, BIOS or game data.
inline std::vector<char> dsFixture() {
    std::vector<char> rom(128*1024);
    std::memcpy(rom.data(),"ROMGARDEN   RGM1",16);
    auto program = [&](int header, uint32_t offset, uint32_t address) {
        uint32_t fields[]{offset,address,address,4};
        std::memcpy(rom.data()+header,fields,sizeof fields);
        uint32_t loop = 0xeafffffe;
        std::memcpy(rom.data()+offset,&loop,sizeof loop);
    };
    // A homebrew image starts its ARM9 program immediately after the header.
    program(0x20,0x200,0x02000000);
    program(0x30,0x8000,0x03800000);
    return rom;
}
