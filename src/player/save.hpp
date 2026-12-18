#pragma once
#include <filesystem>
#include <span>
#include <vector>

class Save {
public:
    Save(std::filesystem::path root, std::span<char> rom);
    Save(const Save&) = delete;
    Save& operator=(const Save&) = delete;
    ~Save();
    void restore(std::span<char> ram);
    void flush(std::span<char> ram);
private:
    std::filesystem::path file;
    void* lock;
    std::vector<char> previous;
};
