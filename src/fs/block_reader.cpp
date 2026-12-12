// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/block_reader.h"

#include "core/checked.h"

#include <cstring>

namespace diskreco {

MemoryReader::MemoryReader(std::vector<uint8_t> data, uint32_t sector_size)
    : data_(std::move(data)), sector_size_(sector_size) {}

bool MemoryReader::read(uint64_t offset, void* buffer, size_t length,
                        std::string& error) {
    uint64_t end = 0;
    if (!checked::add(offset, static_cast<uint64_t>(length), end) || end > data_.size()) {
        error = "in-memory image read outside bounds";
        return false;
    }
    std::memcpy(buffer, data_.data() + static_cast<size_t>(offset), length);
    return true;
}

WindowReader::WindowReader(BlockReader& parent, uint64_t offset, uint64_t size)
    : parent_(parent), offset_(offset), size_(size) {}

bool WindowReader::read(uint64_t offset, void* buffer, size_t length,
                        std::string& error) {
    uint64_t end = 0;
    uint64_t absolute = 0;
    if (!checked::add(offset, static_cast<uint64_t>(length), end) || end > size_ ||
        !checked::add(offset, offset_, absolute)) {
        error = "partition-relative read outside the partition window";
        return false;
    }
    return parent_.read(absolute, buffer, length, error);
}

bool read_range(BlockReader& reader, uint64_t offset, size_t length,
                std::vector<uint8_t>& out, std::string& error) {
    out.assign(length, 0);
    if (length == 0) {
        return true;
    }
    return reader.read(offset, out.data(), length, error);
}

}  // namespace diskreco
