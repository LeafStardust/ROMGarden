#include "core.hpp"
#include "ds_fixture.hpp"
#include "save.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <process.h>

namespace fs = std::filesystem;
#define EXPECT(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

struct Sink : Host {
    void video(const void*, unsigned, unsigned, size_t) override {}
    void audio(const int16_t*, size_t) override {}
};

void rejects(auto operation) {
    try { operation(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Expected operation to be rejected");
}

void exercise(const fs::path& dll, const fs::path& root, std::vector<char> rom) {
    auto game = Save::gameFolder(root, rom);
    Sink sink;
    std::string version;
    std::vector<char> state;
    auto first = game / "Profiles/default";
    auto native = first / "Saves/game.sav";
    auto quick = first / "States/quick.state";
    EXPECT(Save::selected(game) == 1);
    {
        Core core(dll, sink);
        core.load(rom);
        version = core.version();
        Save save(game, 1, version);
        save.restore(core.saveRam());
        save.remember();
        save.renameProfile(1, "First");
        save.renameProfile(2, "Second");
        EXPECT(save.profileName(1) == "First" && save.profileName(2) == "Second");
        EXPECT(Save::selected(game) == 1);
        for (int i = 0; i < 10; ++i) core.run();
        auto ram = core.saveRam();
        EXPECT(!ram.empty());
        ram[0] = 10;
        save.flush(ram);
        save.backup();
        auto name = save.backups().at(0);
        state = core.snapshot();
        save.writeState(0, state);
        save.writeState(9, state);
        EXPECT(save.stateTime(0) != "Empty" && save.stateTime(1) == "Empty");
        EXPECT(save.readState(9) == state);
        ram[0] = 23;
        save.flush(ram);
        save.protect();
        EXPECT(core.loadState(save.readState(0)));
        core.run();
        EXPECT(core.saveRam()[0] == 23);
        EXPECT(std::ifstream(native, std::ios::binary).get() == 23);
        save.recover(name, ram.size());
        EXPECT(save.backups().size() == 3);
        EXPECT(std::ifstream(native, std::ios::binary).get() == 10);
        std::ofstream(first / "Backups" / (name + ".backup"), std::ios::app | std::ios::binary).put('X');
        rejects([&]{ save.recover(name, ram.size()); });
        EXPECT(std::ifstream(native, std::ios::binary).get() == 10);
        rejects([&]{ Save busy(game, 1, version); });
        Save other(game, 2, version);
        rejects([&]{ save.renameProfile(2, "Busy"); });
        other.remember();
        EXPECT(Save::selected(game) == 2);
        other.writeState(0, state);
        fs::copy_file(quick, game / "Profiles/2/States/quick.state", fs::copy_options::overwrite_existing);
        rejects([&]{ other.readState(0); });
        auto different = root / "Data" / "other";
        Save wrongGame(different, 1, version);
        wrongGame.writeState(0, state);
        fs::copy_file(quick, different / "Profiles/default/States/quick.state", fs::copy_options::overwrite_existing);
        rejects([&]{ wrongGame.readState(0); });
    }
    {
        Save mismatch(game, 1, "incompatible");
        rejects([&]{ mismatch.readState(0); });
    }
    {
        Core core(dll, sink);
        core.load(rom);
        Save reopened(game, 1, core.version());
        EXPECT(reopened.profileName(1) == "First" && reopened.profileName(2) == "Second");
        reopened.restore(core.saveRam());
        EXPECT(core.saveRam()[0] == 10);
        EXPECT(core.loadState(reopened.readState(0)));
        core.run();
        std::ofstream(quick, std::ios::app | std::ios::binary).put('X');
        rejects([&]{ reopened.readState(0); });
        auto capacity = core.saveRam().size();
        auto valid = reopened.latestUsable(capacity);
        EXPECT(!valid.empty());
        std::ofstream(native, std::ios::binary).put('!');
        rejects([&]{ reopened.restore(core.saveRam()); });
        reopened.recover(valid, capacity);
        EXPECT(std::ifstream(native, std::ios::binary).get() == 23);
        bool preserved = false;
        for (const auto& entry : fs::directory_iterator(first / "Backups"))
            if (entry.path().extension() == ".damaged")
                preserved = std::ifstream(entry.path(), std::ios::binary).get() == '!';
        EXPECT(preserved);
        fs::rename(first / "Backups", first / "old");
        std::ofstream(first / "Backups").put('x');
        rejects([&]{ reopened.protect(); });
        EXPECT(std::ifstream(native, std::ios::binary).get() == 23);
    }
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 1;
    auto root = fs::temp_directory_path() / ("ROMGarden-storage-" + std::to_string(_getpid()));
    if (!fs::create_directory(root)) return 1;
    int result = 0;
    try {
        std::vector<char> gb(32768);
        const unsigned char code[] = {0xc3,0x50,1,0,0xce,0xed,0x66,0x66};
        std::ranges::copy(code, gb.begin()+256);
        gb[0x147] = 3;
        gb[0x149] = 2;
        gb[0x150] = 0x18;
        gb[0x151] = char(0xfe);
        exercise(argv[1], root, gb);
        std::vector<char> gba(32768);
        const unsigned char branch[] = {0x2e,0,0,0xea};
        const unsigned char arm[] = {0x0e,4,0xa0,0xe3,0,0x10,0xc0,0xe5,0xfe,0xff,0xff,0xea};
        std::ranges::copy(branch,gba.begin());
        std::ranges::copy(arm,gba.begin()+192);
        gba[0xb2] = char(0x96);
        exercise(argv[1], root, gba);
        auto ds = dsFixture();
        auto folder = Save::gameFolder(root,ds);
        for (int pass = 0; pass < 2; ++pass) {
            Sink sink;
            Core core(fs::path(argv[1]).parent_path() / "melondsds_libretro.dll", sink);
            core.load(ds);
            EXPECT(sink.ds && core.saveRam().empty());
            Save save(folder,1,core.version());
            core.run();
            if (!pass) save.writeState(0,core.snapshot());
            EXPECT(core.loadState(save.readState(0)));
            core.run();
        }
        Save mismatch(folder,1,"different DS core");
        rejects([&]{ mismatch.readState(0); });
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    fs::remove_all(root);
    return result;
}
