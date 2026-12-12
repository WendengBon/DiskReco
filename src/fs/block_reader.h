// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Filesystem parsers read through BlockReader rather than touching Win32
// directly.  This keeps them testable with in-memory images and lets a
// partition be presented as a zero-based address space.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "platform/disk_io.h"

namespace diskreco {

class BlockReader {
public:
    virtual ~BlockReader() = default;

    virtual uint64_t size() const = 0;
    virtual uint32_t sector_size() const = 0;

    // Reads exactly `length` bytes.  Returns false and sets `error` on failure;
    // partial reads are never reported as success.
    virtual bool read(uint64_t offset, void* buffer, size_t length,
                      std::string& error) = 0;

    bool read_exact(uint64_t offset, void* buffer, size_t length, std::string& error) {
        return read(offset, buffer, length, error);
    }
};

class MemoryReader : public BlockReader {
public:
    explicit MemoryReader(std::vector<uint8_t> data, uint32_t sector_size = 512);

    uint64_t size() const override { return data_.size(); }
    uint32_t sector_size() const override { return sector_size_; }
    bool read(uint64_t offset, void* buffer, size_t length, std::string& error) override;

    const std::vector<uint8_t>& data() const { return data_; }
    std::vector<uint8_t>& data() { return data_; }

private:
    std::vector<uint8_t> data_;
    uint32_t sector_size_;
};

// Presents [offset, offset + size) of a parent reader as a new block device.
class WindowReader : public BlockReader {
public:
    WindowReader(BlockReader& parent, uint64_t offset, uint64_t size);

    uint64_t size() const override { return size_; }
    uint32_t sector_size() const override { return parent_.sector_size(); }
    bool read(uint64_t offset, void* buffer, size_t length, std::string& error) override;

    uint64_t base_offset() const { return offset_; }

private:
    BlockReader& parent_;
    uint64_t offset_;
    uint64_t size_;
};

class DiskReader : public BlockReader {
public:
    explicit DiskReader(Disk disk) : disk_(std::move(disk)) {}

    uint64_t size() const override { return disk_.size(); }
    uint32_t sector_size() const override { return disk_.sector_size(); }
    bool read(uint64_t offset, void* buffer, size_t length, std::string& error) override {
        return disk_.read(offset, buffer, length, error);
    }
    const Disk& disk() const { return disk_; }

private:
    Disk disk_;
};

// Convenience helper for parsers that need an arbitrary byte range.
bool read_range(BlockReader& reader, uint64_t offset, size_t length,
                std::vector<uint8_t>& out, std::string& error);

}  // namespace diskreco
