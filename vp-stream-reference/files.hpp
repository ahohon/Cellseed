#pragma once
#include "stream.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
namespace stream_file {
inline vp_stream::Bytes read(const std::filesystem::path& path,std::size_t limit){
    std::ifstream f(path,std::ios::binary);
    if(!f)throw std::runtime_error("cannot open "+path.string());
    vp_stream::Bytes v(limit+1);f.read(reinterpret_cast<char*>(v.data()),v.size());
    const auto n=f.gcount();if(f.bad() || n>static_cast<std::streamsize>(limit))throw std::runtime_error("input exceeds limit or read failed");
    v.resize(static_cast<std::size_t>(n));return v;
}
inline void write(const std::filesystem::path& path,const vp_stream::Bytes& v){
    std::ofstream f(path,std::ios::binary);
    if(!f.write(reinterpret_cast<const char*>(v.data()),v.size()))throw std::runtime_error("capture write failed");
}
}
