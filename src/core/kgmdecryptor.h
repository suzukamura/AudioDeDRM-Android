// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/masktable.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace kgm {

enum class Format {
    Unknown,
    Mp3,
    Flac,
    Ogg,
    M4a,
    Wav,
    Aac,
};

// File extension without the leading dot, e.g. "mp3"; empty for Unknown.
const char *formatExtension(Format format) noexcept;
// Human readable name, e.g. "MP3"; empty for Unknown.
const char *formatName(Format format) noexcept;

enum class Status {
    Ok,
    NotKgm,             // container magic did not match
    InvalidHeader,      // header length / payload inconsistent
    TooLarge,           // payload exceeds what the mask table supports
    UnsupportedFormat,  // decoded data is not a recognisable audio stream
    IoError,            // mask table not loaded / other setup problem
    Cancelled,
};

struct Result
{
    Status status = Status::Ok;
    Format format = Format::Unknown;
    std::string message;
    std::vector<std::uint8_t> audio;
};

using ProgressFn = std::function<void(std::uint64_t done, std::uint64_t total)>;
using CancelFn = std::function<bool()>;

class Decryptor
{
public:
    explicit Decryptor(std::shared_ptr<const MaskTable> mask);

    // Decrypts a complete KGM/KGMA/VPR file image held in memory.
    Result decrypt(std::span<const std::uint8_t> input,
                   const ProgressFn &progress = {},
                   const CancelFn &cancelled = {}) const;

    static bool looksLikeKgm(std::span<const std::uint8_t> input) noexcept;
    static bool looksLikeVpr(std::span<const std::uint8_t> input) noexcept;
    static Format sniffFormat(std::span<const std::uint8_t> audio) noexcept;

private:
    std::shared_ptr<const MaskTable> m_mask;
};

} // namespace kgm
