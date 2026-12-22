#pragma once
#include "vp.hpp"
#include <fstream>
#include <stdexcept>
namespace vp_test_io {
inline std::vector<vp_mov::Byte> read(const char* path) {
    std::ifstream f(path,std::ios::binary);
    if(!f)throw std::runtime_error(std::string("cannot open ")+path);
    constexpr auto max=16+16*vp_mov::Program::limit;
    std::vector<vp_mov::Byte> b(max+1);
    f.read(reinterpret_cast<char*>(b.data()),b.size());
    const auto n=f.gcount();
    if(f.bad() || n>static_cast<std::streamsize>(max))throw std::runtime_error("upload read error or size limit");
    b.resize(static_cast<std::size_t>(n));return b;
}
}
