// Packaging tool used by the release build (portable C++17, no Qt):
//
//   halfstar-pack zip   <folder> <out.zip>             zip a folder (contents at the root)
//   halfstar-pack setup <stub.exe> <folder> <out.exe>  zip a folder and append it to the
//                                                      installer stub (single-file setup)
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "miniz.h"

namespace fs = std::filesystem;

static bool zipFolder(const fs::path& folder, std::vector<unsigned char>& out) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (!mz_zip_writer_init_heap(&zip, 0, 1 << 20)) return false;
    bool ok = true;
    for (const auto& e : fs::recursive_directory_iterator(folder)) {
        if (!e.is_regular_file()) continue;
        const std::string name = e.path().lexically_relative(folder).generic_u8string(); // no symlink resolution
        std::ifstream in(e.path(), std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!mz_zip_writer_add_mem(&zip, name.c_str(), data.data(), data.size(), MZ_BEST_COMPRESSION)) { ok = false; break; }
    }
    void* buf = nullptr;
    size_t size = 0;
    if (ok) ok = mz_zip_writer_finalize_heap_archive(&zip, &buf, &size);
    if (ok) out.assign(static_cast<unsigned char*>(buf), static_cast<unsigned char*>(buf) + size);
    mz_zip_writer_end(&zip);
    return ok;
}

static bool readFile(const fs::path& p, std::vector<unsigned char>& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

static bool writeFile(const fs::path& p, const std::vector<unsigned char>& data) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    return bool(out);
}

int main(int argc, char** argv) {
    if (argc == 4 && std::strcmp(argv[1], "zip") == 0) {
        std::vector<unsigned char> zip;
        if (!zipFolder(fs::u8path(argv[2]), zip) || !writeFile(fs::u8path(argv[3]), zip)) {
            std::cerr << "zip failed\n";
            return 1;
        }
        std::cout << "wrote " << argv[3] << " (" << zip.size() << " bytes)\n";
        return 0;
    }
    if (argc == 5 && std::strcmp(argv[1], "setup") == 0) {
        std::vector<unsigned char> stub, zip;
        if (!readFile(fs::u8path(argv[2]), stub)) { std::cerr << "cannot read stub\n"; return 1; }
        if (!zipFolder(fs::u8path(argv[3]), zip)) { std::cerr << "zip failed\n"; return 1; }
        const uint64_t size = zip.size();
        stub.insert(stub.end(), zip.begin(), zip.end());
        for (int i = 0; i < 8; ++i) stub.push_back(static_cast<unsigned char>((size >> (8 * i)) & 0xff));
        const char magic[8] = { 'H', 'S', 'S', 'E', 'T', 'U', 'P', '1' };
        stub.insert(stub.end(), magic, magic + 8);
        if (!writeFile(fs::u8path(argv[4]), stub)) { std::cerr << "cannot write output\n"; return 1; }
        std::cout << "wrote " << argv[4] << " (" << stub.size() << " bytes, payload " << size << ")\n";
        return 0;
    }
    std::cerr << "usage: halfstar-pack zip <folder> <out.zip>\n"
                 "       halfstar-pack setup <stub.exe> <folder> <out.exe>\n";
    return 2;
}
