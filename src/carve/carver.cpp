// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "carve/carver.h"

#include "core/bytes.h"
#include "core/checked.h"

#include <algorithm>
#include <cstring>

namespace diskreco::carve {
namespace {

constexpr size_t kScanChunk = 4 * 1024 * 1024;
constexpr size_t kEndChunk = 1024 * 1024;
constexpr size_t kMaxMagic = 16;
constexpr uint64_t kMaxCandidates = 100000;

struct Signature {
    const char* format;
    const char* extension;
    uint8_t magic[kMaxMagic];
    size_t magic_length;
    size_t end_marker_length;  // bytes carried across chunk boundaries
};

const Signature kSignatures[] = {
    {"JPEG", "jpg", {0xFF, 0xD8, 0xFF}, 3, 2},
    {"PNG", "png", {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}, 8, 8},
    {"PDF", "pdf", {'%', 'P', 'D', 'F', '-'}, 5, 8},
    {"ZIP", "zip", {'P', 'K', 0x03, 0x04}, 4, 4},
};

bool matches(const uint8_t* data, size_t length, const Signature& signature) {
    return length >= signature.magic_length &&
           std::memcmp(data, signature.magic, signature.magic_length) == 0;
}

// Finds the end offset for a file whose signature starts at `start`.
// `limit` is the furthest byte this carver may examine (source end or
// start + max_file_size).  Returns false only on I/O failure.
bool find_end(BlockReader& reader, const Signature& signature, uint64_t start,
              uint64_t limit, uint64_t& end, bool& truncated, std::string& error) {
    truncated = false;
    end = start;

    std::vector<uint8_t> carry;
    std::vector<uint8_t> buffer;
    uint64_t position = start;

    while (position < limit) {
        const size_t want = static_cast<size_t>(
            std::min<uint64_t>(kEndChunk, limit - position));
        buffer.assign(want, 0);
        if (!reader.read(position, buffer.data(), want, error)) {
            return false;
        }

        std::vector<uint8_t> haystack;
        haystack.reserve(carry.size() + buffer.size());
        haystack.insert(haystack.end(), carry.begin(), carry.end());
        haystack.insert(haystack.end(), buffer.begin(), buffer.end());
        const size_t carry_size = carry.size();

        for (size_t i = 0; i + 2 <= haystack.size(); ++i) {
            const uint64_t absolute = position - carry_size + i;
            if (absolute < start) {
                continue;
            }

            if (std::strcmp(signature.format, "JPEG") == 0) {
                if (haystack[i] == 0xFF && i + 1 < haystack.size() &&
                    haystack[i + 1] == 0xD9) {
                    end = absolute + 2;
                    return true;
                }
            } else if (std::strcmp(signature.format, "PNG") == 0) {
                if (i + 8 <= haystack.size() &&
                    std::memcmp(haystack.data() + i, "IEND", 4) == 0) {
                    end = absolute + 8;  // IEND + CRC
                    if (end > limit) {
                        end = limit;
                        truncated = true;
                    }
                    return true;
                }
            } else if (std::strcmp(signature.format, "PDF") == 0) {
                if (i + 5 <= haystack.size() &&
                    std::memcmp(haystack.data() + i, "%%EOF", 5) == 0) {
                    end = absolute + 5;
                    // Consume a trailing CRLF or LF if present.
                    uint8_t tail[2] = {};
                    const uint64_t remaining = limit - end;
                    if (remaining >= 1 &&
                        reader.read(end, tail, static_cast<size_t>(std::min<uint64_t>(2, remaining)),
                                    error)) {
                        if (remaining >= 2 && tail[0] == '\r' && tail[1] == '\n') {
                            end += 2;
                        } else if (tail[0] == '\n') {
                            end += 1;
                        }
                    }
                    return true;
                }
            } else if (std::strcmp(signature.format, "ZIP") == 0) {
                if (i + 4 <= haystack.size() &&
                    std::memcmp(haystack.data() + i, "PK\x05\x06", 4) == 0) {
                    uint8_t eocd[22] = {};
                    if (absolute + 22 > limit ||
                        !reader.read(absolute, eocd, sizeof(eocd), error)) {
                        // Truncated EOCD: fall back to the end of the scanned area.
                        end = limit;
                        truncated = true;
                        return true;
                    }
                    const uint16_t comment_length = bytes::le16(eocd + 20);
                    uint64_t candidate = absolute + 22 + comment_length;
                    if (candidate > limit) {
                        candidate = limit;
                        truncated = true;
                    }
                    end = candidate;
                    return true;
                }
            }
        }

        // Keep enough trailing bytes to detect a marker split across chunks.
        const size_t keep = std::min(signature.end_marker_length, haystack.size());
        carry.assign(haystack.end() - static_cast<std::ptrdiff_t>(keep), haystack.end());
        position += want;
    }

    end = limit;
    truncated = true;
    return true;
}

}  // namespace

bool scan(BlockReader& reader, const Options& options, std::vector<CarvedFile>& files,
          Stats& stats, std::string& error, std::vector<std::string>& warnings) {
    files.clear();
    stats = Stats{};

    const uint64_t source_size = reader.size();
    uint64_t start = std::min(options.start_offset, source_size);
    uint64_t end = source_size;
    if (options.length != 0) {
        uint64_t requested_end = 0;
        if (!checked::add(start, options.length, requested_end)) {
            error = "carve range overflows";
            return false;
        }
        end = std::min(requested_end, source_size);
    }
    if (end <= start) {
        error = "carve range is empty";
        return false;
    }

    std::vector<uint8_t> buffer;
    uint64_t position = start;
    uint64_t candidates = 0;

    while (position < end) {
        const size_t want = static_cast<size_t>(
            std::min<uint64_t>(kScanChunk + kMaxMagic, end - position));
        buffer.assign(want, 0);
        if (!reader.read(position, buffer.data(), want, error)) {
            return false;
        }
        const size_t usable = static_cast<size_t>(
            std::min<uint64_t>(kScanChunk, end - position));

        bool advanced = false;
        for (size_t i = 0; i < usable; ++i) {
            const Signature* found = nullptr;
            for (const Signature& signature : kSignatures) {
                if (matches(buffer.data() + i, buffer.size() - i, signature)) {
                    found = &signature;
                    break;
                }
            }
            if (found == nullptr) {
                continue;
            }

            const uint64_t file_start = position + i;
            if (++candidates > kMaxCandidates) {
                warnings.push_back("Carving stopped after too many signature candidates.");
                stats.files_found = files.size();
                return true;
            }

            uint64_t limit = end;
            if (options.max_file_size != 0) {
                uint64_t capped = 0;
                if (!checked::add(file_start, options.max_file_size, capped)) {
                    capped = end;
                }
                limit = std::min(limit, capped);
            }

            uint64_t file_end = 0;
            bool truncated = false;
            if (!find_end(reader, *found, file_start, limit, file_end, truncated, error)) {
                return false;
            }
            if (file_end <= file_start) {
                continue;
            }

            CarvedFile file;
            file.format = found->format;
            file.extension = found->extension;
            file.offset = file_start;
            file.size = file_end - file_start;
            file.truncated = truncated;
            files.push_back(file);
            ++stats.files_found;
            if (truncated) {
                warnings.push_back(std::string("Carved ") + found->format +
                                   " at offset " + std::to_string(file_start) +
                                   " has no end marker; output may be truncated.");
            }

            position = file_end;
            advanced = true;
            break;
        }

        if (!advanced) {
            position += usable;
            stats.bytes_scanned += usable;
        } else {
            stats.bytes_scanned = position - start;
        }

        if (options.max_files != 0 && files.size() >= options.max_files) {
            break;
        }
        if (options.progress != nullptr && !options.progress(position - start, end - start)) {
            stats.cancelled = true;
            break;
        }
    }

    return true;
}

}  // namespace diskreco::carve
