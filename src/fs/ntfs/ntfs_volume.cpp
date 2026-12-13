// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/ntfs/ntfs_volume.h"

#include "core/checked.h"

#include <algorithm>
#include <cstring>

namespace diskreco::ntfs {
namespace {

constexpr uint64_t kMaxRecords = 16ull * 1024 * 1024;

bool validate_runs(const std::vector<Run>& runs, uint64_t cluster_count,
                   std::string& error) {
    for (const Run& run : runs) {
        if (run.sparse) {
            continue;
        }
        uint64_t end = 0;
        if (!checked::add(run.lcn, run.clusters, end) || end > cluster_count) {
            error = "runlist references clusters outside the volume";
            return false;
        }
    }
    return true;
}

}  // namespace

bool read_runs(BlockReader& reader, const std::vector<Run>& runs,
               uint64_t cluster_size, uint64_t stream_size, uint64_t offset,
               size_t length, std::vector<uint8_t>& out, std::string& error) {
    out.assign(length, 0);
    if (length == 0) {
        return true;
    }
    uint64_t end = 0;
    if (!checked::add(offset, static_cast<uint64_t>(length), end) ||
        end > stream_size) {
        error = "stream read outside the file size";
        return false;
    }

    size_t written = 0;
    uint64_t position = offset;
    while (written < length) {
        const uint64_t vcn = position / cluster_size;
        const uint64_t within = position % cluster_size;
        const size_t chunk = static_cast<size_t>(
            std::min<uint64_t>(cluster_size - within, length - written));

        uint64_t lcn = 0;
        bool sparse = false;
        if (!vcn_to_lcn(runs, vcn, lcn, sparse)) {
            error = "runlist does not cover the requested file offset";
            return false;
        }

        if (!sparse) {
            uint64_t absolute = 0;
            if (!checked::mul(lcn, cluster_size, absolute) ||
                !checked::add(absolute, within, absolute)) {
                error = "cluster offset overflows";
                return false;
            }
            if (!reader.read(absolute, out.data() + written, chunk, error)) {
                return false;
            }
        }
        // Sparse regions remain zero from out.assign().
        written += chunk;
        position += chunk;
    }
    return true;
}

bool Volume::open(BlockReader& reader, Volume& out, std::string& error) {
    if (reader.size() < 512) {
        error = "NTFS volume is smaller than one sector";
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
    volume.record_size_ = boot.file_record_size();

    auto load_record_zero = [&](uint64_t byte_offset, FileRecord& record) -> bool {
        std::vector<uint8_t> raw;
        if (!read_range(reader, byte_offset, volume.record_size_, raw, error)) {
            return false;
        }
        return parse_file_record(raw.data(), raw.size(), boot.bytes_per_sector, 0,
                                 record, error);
    };

    FileRecord record0;
    std::string primary_error;
    if (!load_record_zero(boot.mft_byte_offset(), record0)) {
        primary_error = error;
        if (boot.mft_mirror_lcn == 0 ||
            !load_record_zero(boot.mft_mirror_lcn * boot.cluster_size(), record0)) {
            error = "cannot read the $MFT record: " + primary_error;
            return false;
        }
        volume.warnings_.push_back(
            "Primary $MFT record was unreadable; used the $MFT mirror.");
    }

    const DataStream* mft_data = record0.unnamed_data();
    if (mft_data == nullptr) {
        error = "$MFT record has no unnamed $DATA stream";
        return false;
    }
    if (mft_data->resident) {
        error = "$MFT $DATA stream is unexpectedly resident";
        return false;
    }
    if (mft_data->runs.empty()) {
        error = "$MFT $DATA stream has an empty runlist";
        return false;
    }
    if (mft_data->compressed() || mft_data->encrypted()) {
        error = "$MFT $DATA stream is compressed or encrypted";
        return false;
    }

    std::string run_error;
    if (!validate_runs(mft_data->runs, boot.cluster_count(), run_error)) {
        error = "$MFT runlist is invalid: " + run_error;
        return false;
    }

    volume.mft_runs_ = mft_data->runs;
    volume.mft_size_ = mft_data->real_size != 0 ? mft_data->real_size
                                                : mft_data->allocated_size;
    if (volume.mft_size_ == 0) {
        error = "$MFT has zero size";
        return false;
    }
    volume.record_count_ = volume.mft_size_ / volume.record_size_;
    if (volume.record_count_ == 0) {
        error = "$MFT is smaller than one file record";
        return false;
    }
    if (volume.record_count_ > kMaxRecords) {
        error = "$MFT record count is implausibly large";
        return false;
    }

    if (record0.has_attribute_list) {
        volume.warnings_.push_back(
            "$MFT uses an $ATTRIBUTE_LIST; only the base $DATA extent is scanned. "
            "Files stored in later extents may be missed.");
    }
    if (!mft_data->runs_complete) {
        volume.warnings_.push_back(
            "$MFT runlist does not cover the full $DATA size; the scan may stop early.");
    }
    if (volume.mft_size_ > reader.size()) {
        volume.warnings_.push_back("$MFT size exceeds the volume size; using the volume bound.");
    }

    out = std::move(volume);
    return true;
}

bool Volume::read_record(uint64_t index, FileRecord& out, std::string& error,
                         bool* is_empty_slot) const {
    if (is_empty_slot != nullptr) {
        *is_empty_slot = false;
    }
    if (index >= record_count_) {
        error = "MFT record index out of range";
        return false;
    }
    uint64_t offset = 0;
    if (!checked::mul(index, static_cast<uint64_t>(record_size_), offset)) {
        error = "MFT record offset overflows";
        return false;
    }
    std::vector<uint8_t> raw;
    if (!read_runs(*reader_, mft_runs_, boot_.cluster_size(), mft_size_, offset,
                   record_size_, raw, error)) {
        return false;
    }
    if (is_empty_slot != nullptr) {
        *is_empty_slot = is_zeroed_slot(raw.data(), raw.size());
    }
    return parse_file_record(raw.data(), raw.size(), boot_.bytes_per_sector, index,
                             out, error);
}

bool Volume::read_stream(const DataStream& stream, uint64_t offset, size_t length,
                         std::vector<uint8_t>& out, std::string& error) const {
    if (stream.resident) {
        uint64_t end = 0;
        if (!checked::add(offset, static_cast<uint64_t>(length), end) ||
            end > stream.resident_data.size()) {
            error = "resident stream read outside the value";
            return false;
        }
        out.assign(stream.resident_data.begin() + static_cast<size_t>(offset),
                   stream.resident_data.begin() + static_cast<size_t>(end));
        return true;
    }
    const uint64_t size = stream.real_size != 0 ? stream.real_size
                                                : stream.allocated_size;
    return read_runs(*reader_, stream.runs, boot_.cluster_size(), size, offset,
                     length, out, error);
}

}  // namespace diskreco::ntfs
