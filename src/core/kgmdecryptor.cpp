// SPDX-License-Identifier: GPL-3.0-or-later
//
// KGM / KGMA / VPR decryption, ported from unlock-music
// <https://gitee.com/ix64/unlock-music> src/decrypt/kgm.ts
// (MIT License, Copyright (c) 2019-2021 MengYX).
#include "core/kgmdecryptor.h"

#include "core/kgmtables.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace kgm {
namespace {

// Minimum size that still contains the 17-byte key at offset 0x1c.
constexpr std::size_t kMinHeaderLength = 0x2C;
constexpr std::size_t kKeyOffset = 0x1C;
constexpr std::size_t kKeyLength = 17; // 16 bytes from the file + one zero byte
constexpr std::size_t kChunkSize = 1u << 20; // 1 MiB, also the cancel granularity

inline std::uint8_t transform(std::uint8_t value) noexcept
{
    return static_cast<std::uint8_t>(value ^ ((value & 0x0F) << 4));
}

inline bool hasPrefix(std::span<const std::uint8_t> data, const std::uint8_t *magic,
                      std::size_t magicSize) noexcept
{
    return data.size() >= magicSize && std::memcmp(data.data(), magic, magicSize) == 0;
}

inline std::uint32_t readLe32(const std::uint8_t *p) noexcept
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

} // namespace

const char *formatExtension(Format format) noexcept
{
    switch (format) {
    case Format::Mp3:
        return "mp3";
    case Format::Flac:
        return "flac";
    case Format::Ogg:
        return "ogg";
    case Format::M4a:
        return "m4a";
    case Format::Wav:
        return "wav";
    case Format::Aac:
        return "aac";
    case Format::Unknown:
        break;
    }
    return "";
}

const char *formatName(Format format) noexcept
{
    switch (format) {
    case Format::Mp3:
        return "MP3";
    case Format::Flac:
        return "FLAC";
    case Format::Ogg:
        return "OGG";
    case Format::M4a:
        return "M4A";
    case Format::Wav:
        return "WAV";
    case Format::Aac:
        return "AAC";
    case Format::Unknown:
        break;
    }
    return "";
}

Decryptor::Decryptor(std::shared_ptr<const MaskTable> mask) : m_mask(std::move(mask)) {}

bool Decryptor::looksLikeKgm(std::span<const std::uint8_t> input) noexcept
{
    return hasPrefix(input, kKgmHeader.data(), kKgmHeader.size());
}

bool Decryptor::looksLikeVpr(std::span<const std::uint8_t> input) noexcept
{
    return hasPrefix(input, kVprHeader.data(), kVprHeader.size());
}

Format Decryptor::sniffFormat(std::span<const std::uint8_t> audio) noexcept
{
    if (audio.size() >= 4 && std::memcmp(audio.data(), "fLaC", 4) == 0)
        return Format::Flac;
    if (audio.size() >= 4 && std::memcmp(audio.data(), "OggS", 4) == 0)
        return Format::Ogg;
    if (audio.size() >= 12 && std::memcmp(audio.data(), "RIFF", 4) == 0
        && std::memcmp(audio.data() + 8, "WAVE", 4) == 0)
        return Format::Wav;
    if (audio.size() >= 8 && std::memcmp(audio.data() + 4, "ftyp", 4) == 0)
        return Format::M4a;
    if (audio.size() >= 3 && std::memcmp(audio.data(), "ID3", 3) == 0)
        return Format::Mp3;
    if (audio.size() >= 2 && audio[0] == 0xFF && (audio[1] & 0xE0) == 0xE0) {
        // ADTS AAC: 12-bit sync + layer 00 (0xFFF0/0xFFF1/0xFFF8/0xFFF9).
        if ((audio[1] & 0xF6) == 0xF0)
            return Format::Aac;
        return Format::Mp3;
    }
    return Format::Unknown;
}

Result Decryptor::decrypt(std::span<const std::uint8_t> input, const ProgressFn &progress,
                          const CancelFn &cancelled) const
{
    Result result;

    if (!m_mask) {
        result.status = Status::IoError;
        result.message = "未加载 KGM 掩码表";
        return result;
    }

    const bool isVpr = looksLikeVpr(input);
    if (!isVpr && !looksLikeKgm(input)) {
        result.status = Status::NotKgm;
        result.message = "不是有效的 KGM / KGMA / VPR 文件（文件头不匹配）";
        return result;
    }

    if (input.size() < kMinHeaderLength) {
        result.status = Status::InvalidHeader;
        result.message = "文件头不完整";
        return result;
    }

    const std::uint32_t headerLength = readLe32(input.data() + 0x10);
    if (headerLength < kMinHeaderLength || headerLength >= input.size()) {
        result.status = Status::InvalidHeader;
        result.message = "文件头长度无效（可能文件已损坏）";
        return result;
    }

    const std::size_t audioSize = input.size() - headerLength;
    const auto total = static_cast<std::uint64_t>(audioSize);
    if (total > m_mask->maxAudioBytes()) {
        result.status = Status::TooLarge;
        result.message = "音频数据超出掩码表上限（64 MiB），暂不支持该文件";
        return result;
    }

    // The reference implementation allocates a 17-byte key buffer but only
    // copies 16 bytes (offset 0x1c..0x2b); the last byte stays zero.
    std::array<std::uint8_t, kKeyLength> key{};
    std::memcpy(key.data(), input.data() + kKeyOffset, kKeyLength - 1);

    result.audio.resize(audioSize);
    const std::uint8_t *source = input.data() + headerLength;
    std::uint8_t *destination = result.audio.data();
    const std::uint8_t *mask = m_mask->data();

    for (std::size_t base = 0; base < audioSize; base += kChunkSize) {
        if (cancelled && cancelled()) {
            result.status = Status::Cancelled;
            result.message = "已取消";
            result.audio.clear();
            return result;
        }

        const std::size_t count = std::min(kChunkSize, audioSize - base);
        for (std::size_t j = 0; j < count; ++j) {
            const std::size_t i = base + j;

            // med8 = key[i % 17] ^ byte; then fold the low nibble into the high nibble.
            std::uint8_t med = transform(static_cast<std::uint8_t>(key[i % key.size()] ^ source[i]));

            // msk8 = predefined[i % 272] ^ mask[i >> 4]; same nibble folding.
            std::uint8_t msk = transform(
                static_cast<std::uint8_t>(kMaskPredefined[i % kMaskPredefined.size()] ^ mask[i >> 4]));

            std::uint8_t value = static_cast<std::uint8_t>(med ^ msk);
            if (isVpr)
                value ^= kVprMaskDiff[i % kVprMaskDiff.size()];
            destination[i] = value;
        }

        if (progress)
            progress(static_cast<std::uint64_t>(base + count), total);
    }

    result.format = sniffFormat(result.audio);
    if (result.format == Format::Unknown) {
        result.status = Status::UnsupportedFormat;
        result.message = "无法识别解密后的音频格式（文件可能已损坏或并非酷狗加密音频）";
        result.audio.clear();
        return result;
    }

    result.status = Status::Ok;
    return result;
}

} // namespace kgm
