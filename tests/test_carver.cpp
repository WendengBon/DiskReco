// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "carve/carver.h"
#include "fs/block_reader.h"

#include <cstring>
#include <vector>

using namespace diskreco;

namespace {

void append(std::vector<uint8_t>& out, const void* data, size_t length) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    out.insert(out.end(), bytes, bytes + length);
}

void append_ascii(std::vector<uint8_t>& out, const char* text) {
    append(out, text, std::strlen(text));
}

void append_jpeg(std::vector<uint8_t>& out) {
    const uint8_t header[] = {0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F'};
    append(out, header, sizeof(header));
    const uint8_t payload[] = {0x01, 0x02, 0x03, 0x04};
    append(out, payload, sizeof(payload));
    const uint8_t eoi[] = {0xFF, 0xD9};
    append(out, eoi, sizeof(eoi));
}

void append_pdf(std::vector<uint8_t>& out) {
    append_ascii(out, "%PDF-1.4\n1 0 obj\n<<>>\nendobj\ntrailer\n%%EOF\r\n");
}

void append_png(std::vector<uint8_t>& out) {
    const uint8_t header[] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    append(out, header, sizeof(header));
    append_ascii(out, "IHDR");
    const uint8_t iend[] = {'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82};
    append(out, iend, sizeof(iend));
}

void append_zip(std::vector<uint8_t>& out) {
    const uint8_t local[] = {'P', 'K', 0x03, 0x04, 0x14, 0x00};
    append(out, local, sizeof(local));
    append_ascii(out, "payload");
    const uint8_t eocd[] = {'P', 'K', 0x05, 0x06};
    append(out, eocd, sizeof(eocd));
    uint8_t rest[18] = {};
    append(out, rest, sizeof(rest));
}

}  // namespace

TEST(carver_finds_supported_formats) {
    std::vector<uint8_t> disk;
    append_jpeg(disk);
    const size_t jpeg_end = disk.size();
    append_pdf(disk);
    const size_t pdf_end = disk.size();
    append_png(disk);
    const size_t png_end = disk.size();
    append_zip(disk);

    MemoryReader reader(disk);
    carve::Options options;
    std::vector<carve::CarvedFile> files;
    carve::Stats stats;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(carve::scan(reader, options, files, stats, error, warnings));
    CHECK_EQ(files.size(), 4u);
    if (files.size() == 4) {
        CHECK_EQ(files[0].format, std::string("JPEG"));
        CHECK_EQ(files[0].offset, 0u);
        CHECK_EQ(files[0].size, static_cast<uint64_t>(jpeg_end));
        CHECK_EQ(files[1].format, std::string("PDF"));
        CHECK_EQ(files[1].offset, static_cast<uint64_t>(jpeg_end));
        CHECK_EQ(files[1].size, static_cast<uint64_t>(pdf_end - jpeg_end));
        CHECK_EQ(files[2].format, std::string("PNG"));
        CHECK_EQ(files[2].size, static_cast<uint64_t>(png_end - pdf_end));
        CHECK_EQ(files[3].format, std::string("ZIP"));
        CHECK_EQ(files[3].offset, static_cast<uint64_t>(png_end));
    }
}

TEST(carver_marks_unterminated_file_partial) {
    std::vector<uint8_t> disk;
    append_jpeg(disk);
    disk.pop_back();
    disk.pop_back();

    MemoryReader reader(disk);
    carve::Options options;
    options.max_file_size = 1024 * 1024;
    std::vector<carve::CarvedFile> files;
    carve::Stats stats;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(carve::scan(reader, options, files, stats, error, warnings));
    CHECK_EQ(files.size(), 1u);
    CHECK(files[0].truncated);
    CHECK(!warnings.empty());
}

TEST(carver_respects_max_files) {
    std::vector<uint8_t> disk;
    append_pdf(disk);
    append_pdf(disk);
    append_pdf(disk);

    MemoryReader reader(disk);
    carve::Options options;
    options.max_files = 2;
    std::vector<carve::CarvedFile> files;
    carve::Stats stats;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(carve::scan(reader, options, files, stats, error, warnings));
    CHECK_EQ(files.size(), 2u);
}
