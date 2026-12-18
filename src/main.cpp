#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using Json = nlohmann::json;

void inspect(const fs::path& manifest) {
    std::ifstream input(manifest);
    if (!input) throw std::runtime_error("Cannot open " + manifest.string());
    auto data = Json::parse(input);
    const auto& chapters = data.at("chapters");
    if (!chapters.is_array() || chapters.empty()) throw std::runtime_error("Expected chapters");
    std::cout << data.at("title").get<std::string>() << "\n\n";
    std::set<std::string> names;
    auto show = [&](const Json& game) {
        auto name = game.at("rom").get<std::string>();
        if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") != std::string::npos ||
            fs::path(name).extension() != ".gba" || !names.insert(name).second)
            throw std::runtime_error("Invalid or duplicate ROM filename");
        auto path = manifest.parent_path() / "ROMs" / name;
        std::cout << game.at("title").get<std::string>()
                  << (fs::is_regular_file(path) ? " [found] " : " [missing] ") << name << '\n';
    };
    for (const auto& chapter : chapters) {
        show(chapter);
        if (chapter.contains("variant")) {
            std::cout << "  Alternative: ";
            show(chapter.at("variant"));
        }
    }
    std::cout << "\n" << chapters.size() << " chapters, " << names.size() << " games\n";
}

int main(int argc, char** argv) {
    bool interactive = argc == 1;
    int result = 0;
    try {
        if (interactive)
            inspect(fs::absolute(argv[0]).parent_path() / "collections/dark-rising/collection.json");
        else if (argc == 3 && std::string(argv[1]) == "--check")
            inspect(argv[2]);
        else throw std::runtime_error("Usage: ROMGarden [--check collection.json]");
    } catch (const std::exception& e) {
        std::cerr << "ROMGarden: " << e.what() << '\n';
        result = 1;
    }
    if (interactive) {
        std::cout << "\nPress Enter to close.";
        std::cin.get();
    }
    return result;
}
