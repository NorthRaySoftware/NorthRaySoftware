// NorthRay Capture: a file written through a 1 MB buffer, for the Matroska writer (recordings and
// saved replays). Earlier bytes can be patched (cluster and segment sizes).
#pragma once

#include "ncap/mkv.hpp"

#include <windows.h>

#include <cstring>
#include <string>
#include <vector>

namespace ncap::output {

class FileSink : public mkv::Sink {
public:
    explicit FileSink(const std::wstring& path) {
        h_ = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        buf_.reserve(1 << 20);
    }
    ~FileSink() override { close(); }
    bool ok() const { return h_ != INVALID_HANDLE_VALUE && !failed_; }
    bool write(const std::uint8_t* d, std::size_t n) override {
        buf_.insert(buf_.end(), d, d + n);
        pos_ += n;
        return buf_.size() < (1 << 20) || flush();
    }
    bool writeAt(std::uint64_t at, const std::uint8_t* d, std::size_t n) override {
        if (at >= written_) {   // still in the buffer
            if (at - written_ + n > buf_.size()) return false;
            std::memcpy(buf_.data() + (at - written_), d, n);
            return true;
        }
        if (!flush()) return false;
        LARGE_INTEGER p;
        p.QuadPart = (LONGLONG)at;
        DWORD w = 0;
        const bool ok = SetFilePointerEx(h_, p, nullptr, FILE_BEGIN) && WriteFile(h_, d, (DWORD)n, &w, nullptr) && w == n;
        p.QuadPart = 0;
        SetFilePointerEx(h_, p, nullptr, FILE_END);
        if (!ok) failed_ = true;
        return ok;
    }
    std::uint64_t position() const override { return pos_; }
    bool flush() {
        if (h_ == INVALID_HANDLE_VALUE || failed_) return false;
        if (buf_.empty()) return true;
        DWORD w = 0;
        if (!WriteFile(h_, buf_.data(), (DWORD)buf_.size(), &w, nullptr) || w != buf_.size()) {
            failed_ = true;
            return false;
        }
        written_ += buf_.size();
        buf_.clear();
        return true;
    }
    void close() {
        if (h_ == INVALID_HANDLE_VALUE) return;
        flush();
        FlushFileBuffers(h_);
        CloseHandle(h_);
        h_ = INVALID_HANDLE_VALUE;
    }

private:
    HANDLE h_ = INVALID_HANDLE_VALUE;
    std::vector<std::uint8_t> buf_;
    std::uint64_t pos_ = 0, written_ = 0;
    bool failed_ = false;
};

}  // namespace ncap::output
