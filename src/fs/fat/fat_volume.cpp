// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/fat/fat_volume.h"

#include "core/checked.h"
#include "platform/utf.h"

#include <algorithm>
#include <cstring>
#include <cwctype>

namespace diskreco::fat {
namespace {

constexpr uint64_t kMaxDirectoryBytes = 64ull * 1024 * 1024;
constexpr uint64_t kFatCacheSize = 4096;
constexpr size_t kMaxChainClusters = 8ull * 1024 * 1024;

bool is_end_of_chain(const BootSector& boot, uint32_t value) {
    switch (boot.type) {
        case FatType::Fat12: return value >= 0x0FF8;
        case FatType::Fat16: return value >= 0xFFF8;
        case FatType::Fat32: return value >= 0x0FFFFFF8;
    }
    return true;
}

bool is_bad_cluster(const BootSector& boot, uint32_t value) {
    switch (boot.type) {
        case FatType::Fat12: return value == 0x0FF7;
        case FatType::Fat16: return value == 0xFFF7;
        case FatType::Fat32: return value == 0x0FFFFFF7;
    }
    return false;
}

std::wstring extension_of(const std::wstring& name) {
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos || dot + 1 >= name.size()) {
        return {};
    }
    std::wstring extension = name.substr(dot + 1);
    for (wchar_t& c : extension) {
        c = static_cast<wchar_t>(::towlower(c));
    }
    return extension;
}

bool starts_with(const uint8_t* data, size_t length, const uint8_t* magic, size_t magic_length) {
    return length >= magic_length && std::memcmp(data, magic, magic_length) == 0;
}

bool mostly_text(const uint8_t* data, size_t length) {
    if (length == 0) {
        return false;
    }
    size_t printable = 0;
    for (size_t i = 0; i < length; ++i) {
        const uint8_t c = data[i];
        if (c == 0) {
            continue;
        }
        if ((c >= 0x20 && c < 0x7F) || c == '\r' || c == '\n' || c == '\t' || c >= 0x80) {
            ++printable;
        }
    }
    return printable * 10 >= length * 9;
}

}  // namespace

bool Volume::open(BlockReader& reader, Volume& out, std::string& error,
                  std::vector<std::string>& warnings) {
    if (reader.size() < 512) {
        error = "FAT volume is smaller than one sector";
        return false;
    }
    uint8_t boot_bytes[512];
    if (!reader.read(0, boot_bytes, sizeof(boot_bytes), error)) {
        return false;
    }
    BootSector boot;
    if (!parse_boot_sector(boot_bytes, sizeof(boot_bytes), boot, error)) {
        return false;
    }

    Volume volume;
    volume.reader_ = &reader;
    volume.boot_ = boot;
    volume.fat_offset_ = static_cast<uint64_t>(boot.fat_start_sector()) *
                         boot.bytes_per_sector;
    volume.root_offset_ = boot.root_dir_start_sector() * boot.bytes_per_sector;

    if (boot.fat32()) {
        if (boot.fs_info_sector != 0 && boot.fs_info_sector >= boot.reserved_sectors) {
            warnings.push_back("FAT32 FSInfo sector lies outside the reserved area.");
        }
    } else {
        const uint64_t root_bytes = boot.root_dir_sectors() * boot.bytes_per_sector;
        if (root_bytes == 0) {
            warnings.push_back("FAT12/16 root directory is empty.");
        }
    }

    out = std::move(volume);
    return true;
}

bool Volume::read_fat_bytes(uint64_t offset, uint8_t* out, size_t length,
                            std::string& error) const {
    const uint64_t fat_bytes = boot_.fat_size_sectors() * boot_.bytes_per_sector;
    uint64_t end = 0;
    if (!checked::add(offset, length, end) || end > fat_bytes) {
        error = "FAT entry lies outside the FAT";
        return false;
    }

    size_t copied = 0;
    while (copied < length) {
        const uint64_t position = offset + copied;
        const uint64_t block_start = position / kFatCacheSize * kFatCacheSize;
        if (block_start != fat_cache_offset_) {
            uint64_t block_end = 0;
            if (!checked::add(block_start, kFatCacheSize, block_end)) {
                error = "FAT cache offset overflows";
                return false;
            }
            block_end = std::min(block_end, fat_bytes);
            const size_t block_length = static_cast<size_t>(block_end - block_start);
            fat_cache_.assign(block_length, 0);
            if (!reader_->read(fat_offset_ + block_start, fat_cache_.data(), block_length,
                               error)) {
                fat_cache_offset_ = UINT64_MAX;
                return false;
            }
            fat_cache_offset_ = block_start;
        }
        const size_t within = static_cast<size_t>(position - fat_cache_offset_);
        const size_t available = fat_cache_.size() - within;
        const size_t chunk = std::min(length - copied, available);
        std::memcpy(out + copied, fat_cache_.data() + within, chunk);
        copied += chunk;
    }
    return true;
}

bool Volume::read_fat_entry(uint32_t cluster, uint32_t& value,
                            std::string& error) const {
    if (!valid_cluster(cluster)) {
        error = "cluster number is outside the data area";
        return false;
    }
    uint8_t bytes[4] = {};
    switch (boot_.type) {
        case FatType::Fat12: {
            const uint64_t offset = static_cast<uint64_t>(cluster) +
                                    static_cast<uint64_t>(cluster) / 2;
            if (!read_fat_bytes(offset, bytes, 2, error)) {
                return false;
            }
            const uint16_t word = static_cast<uint16_t>(bytes[0]) |
                                  static_cast<uint16_t>(static_cast<uint16_t>(bytes[1]) << 8);
            value = (cluster & 1) ? static_cast<uint32_t>(word >> 4)
                                  : static_cast<uint32_t>(word & 0x0FFF);
            return true;
        }
        case FatType::Fat16: {
            const uint64_t offset = static_cast<uint64_t>(cluster) * 2;
            if (!read_fat_bytes(offset, bytes, 2, error)) {
                return false;
            }
            value = static_cast<uint32_t>(bytes[0]) |
                    (static_cast<uint32_t>(bytes[1]) << 8);
            return true;
        }
        case FatType::Fat32: {
            const uint64_t offset = static_cast<uint64_t>(cluster) * 4;
            if (!read_fat_bytes(offset, bytes, 4, error)) {
                return false;
            }
            value = (static_cast<uint32_t>(bytes[0]) |
                     (static_cast<uint32_t>(bytes[1]) << 8) |
                     (static_cast<uint32_t>(bytes[2]) << 16) |
                     (static_cast<uint32_t>(bytes[3]) << 24)) &
                    0x0FFFFFFF;
            return true;
        }
    }
    error = "unsupported FAT type";
    return false;
}

bool Volume::read_cluster(uint32_t cluster, std::vector<uint8_t>& out,
                          std::string& error) const {
    uint64_t offset = 0;
    if (!cluster_offset(boot_, cluster, offset)) {
        error = "cluster number is outside the data area";
        return false;
    }
    out.assign(static_cast<size_t>(boot_.cluster_size()), 0);
    return reader_->read(offset, out.data(), out.size(), error);
}

bool Volume::read_root_directory(std::vector<uint8_t>& out,
                                 std::string& error) const {
    if (boot_.fat32()) {
        return read_directory(boot_.root_cluster, out, error);
    }
    const uint64_t bytes = boot_.root_dir_sectors() * boot_.bytes_per_sector;
    if (bytes == 0 || bytes > kMaxDirectoryBytes) {
        error = "FAT12/16 root directory has an invalid size";
        return false;
    }
    out.assign(static_cast<size_t>(bytes), 0);
    return reader_->read(root_offset_, out.data(), out.size(), error);
}

bool Volume::read_directory(uint32_t first_cluster, std::vector<uint8_t>& out,
                            std::string& error) const {
    out.clear();
    if (!valid_cluster(first_cluster)) {
        error = "directory first cluster is outside the data area";
        return false;
    }

    std::vector<uint8_t> cluster_buffer;
    uint32_t cluster = first_cluster;
    for (size_t visited = 0; visited < kMaxChainClusters; ++visited) {
        if (!read_cluster(cluster, cluster_buffer, error)) {
            return false;
        }
        out.insert(out.end(), cluster_buffer.begin(), cluster_buffer.end());
        if (out.size() > kMaxDirectoryBytes) {
            error = "directory is implausibly large (possible loop)";
            return false;
        }

        uint32_t next = 0;
        if (!read_fat_entry(cluster, next, error)) {
            return false;
        }
        if (next == 0 || is_end_of_chain(boot_, next) || is_bad_cluster(boot_, next) ||
            !valid_cluster(next)) {
            return true;
        }
        if (next == cluster) {
            error = "directory cluster chain loops onto itself";
            return false;
        }
        cluster = next;
    }
    error = "directory cluster chain is too long";
    return false;
}

bool Volume::locate_file(const DirEntry& entry, FileLocation& location,
                         std::string& error) const {
    location = FileLocation{};
    if (entry.size == 0) {
        return true;
    }
    if (!valid_cluster(entry.first_cluster)) {
        error = "file first cluster is outside the data area";
        return false;
    }

    const uint64_t cluster_size = boot_.cluster_size();
    const uint64_t needed = (static_cast<uint64_t>(entry.size) + cluster_size - 1) /
                            cluster_size;
    if (needed > kMaxChainClusters) {
        error = "file needs an implausibly large cluster chain";
        return false;
    }

    uint32_t cluster = entry.first_cluster;
    bool saw_free = false;
    for (uint64_t i = 0; i < needed; ++i) {
        if (!valid_cluster(cluster)) {
            location.truncated = true;
            break;
        }
        location.clusters.push_back(cluster);
        if (location.clusters.size() == needed) {
            break;
        }

        uint32_t next = 0;
        if (!read_fat_entry(cluster, next, error)) {
            return false;
        }
        if (next == 0) {
            saw_free = true;
            break;
        }
        if (is_end_of_chain(boot_, next) || is_bad_cluster(boot_, next) ||
            !valid_cluster(next)) {
            location.truncated = true;
            break;
        }
        cluster = next;
    }

    if (location.clusters.size() < needed && saw_free) {
        // Deleted files usually have their FAT chain cleared.  The data area is
        // often still contiguous; read forward by the recorded size.
        if (location.clusters.size() != 1) {
            location.truncated = true;
            return true;
        }
        const uint64_t last = static_cast<uint64_t>(entry.first_cluster) + needed - 1;
        if (last > max_cluster()) {
            location.truncated = true;
            return true;
        }
        location.clusters.clear();
        for (uint64_t i = 0; i < needed; ++i) {
            location.clusters.push_back(static_cast<uint32_t>(entry.first_cluster + i));
        }
        location.contiguous_assumed = true;
    }
    if (location.clusters.size() < needed) {
        location.truncated = true;
    }
    return true;
}

bool Volume::read_location(const DirEntry& entry, const FileLocation& location,
                           uint64_t offset, size_t length, std::vector<uint8_t>& out,
                           std::string& error) const {
    out.assign(length, 0);
    if (length == 0) {
        return true;
    }
    uint64_t end = 0;
    if (!checked::add(offset, static_cast<uint64_t>(length), end) ||
        end > entry.size) {
        error = "file read outside the recorded size";
        return false;
    }

    const uint64_t cluster_size = boot_.cluster_size();
    size_t written = 0;
    uint64_t position = offset;
    while (written < length) {
        const uint64_t index = position / cluster_size;
        const uint64_t within = position % cluster_size;
        if (index >= location.clusters.size()) {
            error = "cluster chain is shorter than the requested range";
            return false;
        }
        const size_t chunk = static_cast<size_t>(
            std::min<uint64_t>(cluster_size - within, length - written));
        uint64_t cluster_byte = 0;
        if (!cluster_offset(boot_, location.clusters[static_cast<size_t>(index)],
                            cluster_byte)) {
            error = "cluster chain references an invalid cluster";
            return false;
        }
        if (!reader_->read(cluster_byte + within, out.data() + written, chunk, error)) {
            return false;
        }
        written += chunk;
        position += chunk;
    }
    return true;
}

bool content_matches_extension(const std::wstring& file_name, const uint8_t* data,
                               size_t length) {
    const std::wstring extension = extension_of(file_name);
    if (extension.empty() || data == nullptr) {
        return false;
    }
    static const uint8_t kJpeg[] = {0xFF, 0xD8, 0xFF};
    static const uint8_t kPng[] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    static const uint8_t kPdf[] = {'%', 'P', 'D', 'F'};
    static const uint8_t kZip[] = {'P', 'K', 0x03, 0x04};
    static const uint8_t kOle[] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};

    if (extension == L"jpg" || extension == L"jpeg") {
        return starts_with(data, length, kJpeg, sizeof(kJpeg));
    }
    if (extension == L"png") {
        return starts_with(data, length, kPng, sizeof(kPng));
    }
    if (extension == L"pdf") {
        return starts_with(data, length, kPdf, sizeof(kPdf));
    }
    if (extension == L"zip" || extension == L"docx" || extension == L"xlsx" ||
        extension == L"pptx" || extension == L"jar") {
        return starts_with(data, length, kZip, sizeof(kZip));
    }
    if (extension == L"doc" || extension == L"xls" || extension == L"ppt") {
        return starts_with(data, length, kOle, sizeof(kOle));
    }
    if (extension == L"exe" || extension == L"dll" || extension == L"sys") {
        static const uint8_t kMz[] = {'M', 'Z'};
        return starts_with(data, length, kMz, sizeof(kMz));
    }
    if (extension == L"txt" || extension == L"log" || extension == L"ini" ||
        extension == L"csv" || extension == L"html" || extension == L"htm" ||
        extension == L"xml" || extension == L"json") {
        return mostly_text(data, length);
    }
    return false;
}

}  // namespace diskreco::fat
