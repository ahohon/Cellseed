#pragma once
#include "cellseed/cpu.hpp"
#include <iosfwd>
#include <memory>
namespace cellseed {
// One process-private regular file. This type has no host-file operations.
class RamOutput {
public:
    enum class Profile { output_txt_truncate, rsxtimestamp_append };
private:
    const Profile profile_;
    [[nodiscard]] std::string_view path() const noexcept {
        return profile_==Profile::rsxtimestamp_append?"/dev_hdd0/tmp/rsxtimestamp.log":"/app_home/output.txt";
    }
public:
    static constexpr std::size_t capacity=1024*1024;
private:
    // Allocate the fixed quota once during host-side profile construction.
    // Guest writes are noexcept and never allocate; even a direct RamOutput
    // instance needs only metadata on the stack.
    const std::unique_ptr<std::uint8_t[]> content_=std::make_unique<std::uint8_t[]>(capacity);
    std::size_t size_=0,position_=0;
    bool exists_=false,live_=false,virtual_chmod_=false,virtual_fstat_=false,virtual_lseek_=false;
    std::uint64_t opens_=0,writes_=0,closes_=0,chmods_=0,fstats_=0,seeks_=0;
    std::uint64_t atime_=0,mtime_=0,ctime_=0;
    std::uint32_t mode_=0;
public:
    explicit RamOutput(Profile profile=Profile::output_txt_truncate):profile_(profile){}
    [[nodiscard]] bool enable_virtual_chmod() noexcept {
        if(profile_!=Profile::rsxtimestamp_append || exists_ || virtual_chmod_)return false;
        virtual_chmod_=true;return true;
    }
    [[nodiscard]] bool enable_virtual_fstat() noexcept {
        if(profile_!=Profile::rsxtimestamp_append || exists_ || !virtual_chmod_ || virtual_fstat_)return false;
        virtual_fstat_=true;return true;
    }
    [[nodiscard]] bool enable_virtual_lseek() noexcept {
        if(profile_!=Profile::rsxtimestamp_append || exists_ || !virtual_fstat_ || virtual_lseek_)return false;
        virtual_lseek_=true;return true;
    }
    [[nodiscard]] Stop syscall(std::uint64_t,Ppu&,Memory&,std::uint64_t virtual_us=0,bool admitted_mapped_source=false) noexcept;
    [[nodiscard]] bool exists() const {return exists_;}
    [[nodiscard]] bool live() const {return live_;}
    [[nodiscard]] auto opens() const {return opens_;}
    [[nodiscard]] auto writes() const {return writes_;}
    [[nodiscard]] auto closes() const {return closes_;}
    [[nodiscard]] auto chmods() const {return chmods_;}
    [[nodiscard]] auto fstats() const {return fstats_;}
    [[nodiscard]] auto seeks() const {return seeks_;}
    [[nodiscard]] auto position() const {return position_;}
    [[nodiscard]] auto mode() const {return mode_;}
    [[nodiscard]] std::span<const std::uint8_t> bytes() const {return {content_.get(),size_};}
    void process_terminated() noexcept {live_=false;position_=0;}
    void print_capture(std::ostream&, bool include_data=true) const;
};
}
