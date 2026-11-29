// SPDX-License-Identifier: GPL-3.0-or-later
//
// NCM decryption, ported from unlock-music src/decrypt/ncm.ts
// (MIT License, Copyright (c) 2019-2021 MengYX).
#include "core/ncm/ncmdecryptor.h"

extern "C" {
#include "tiny-aes-c/aes.h"
}

#include <algorithm>
#include <array>
#include <cstring>
#include <numeric>
#include <vector>

namespace dedrm {
namespace {

constexpr std::array<std::uint8_t, 8> kNcmMagic{
    0x43, 0x54, 0x45, 0x4E, 0x46, 0x44, 0x41, 0x4D, // "CTENFDAM"
};

// 687a4852416d736f356b496e62617857
constexpr std::array<std::uint8_t, 16> kCoreKey{
    0x68, 0x7A, 0x48, 0x52, 0x41, 0x6D, 0x73, 0x6F,
    0x35, 0x6B, 0x49, 0x6E, 0x62, 0x61, 0x78, 0x57,
};

constexpr std::size_t kKeyPrefixLength = 17; // "neteasecloudmusic"

std::uint32_t readLe32(const std::uint8_t *p) noexcept
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

bool hasMagic(std::span<const std::uint8_t> data) noexcept
{
    return data.size() >= kNcmMagic.size()
        && std::memcmp(data.data(), kNcmMagic.data(), kNcmMagic.size()) == 0;
}

kgm::Result failure(kgm::Status status, std::string message)
{
    kgm::Result result;
    result.status = status;
    result.message = std::move(message);
    return result;
}

} // namespace

kgm::Result NcmDecryptor::decrypt(std::span<const std::uint8_t> input,
                                  const kgm::ProgressFn &progress,
                                  const kgm::CancelFn &cancelled) const
{
    if (!hasMagic(input))
        return failure(kgm::Status::InvalidHeader, "不是有效的网易云 NCM 文件（文件头不匹配）");

    if (input.size() < 14)
        return failure(kgm::Status::InvalidHeader, "NCM 文件头不完整");

    std::size_t offset = 10;
    if (offset + 4 > input.size())
        return failure(kgm::Status::InvalidHeader, "NCM 密钥长度缺失");

    const std::uint32_t keyLength = readLe32(input.data() + offset);
    offset += 4;
    if (keyLength == 0 || keyLength % 16 != 0 || keyLength > input.size() - offset)
        return failure(kgm::Status::InvalidHeader, "NCM 密钥数据无效");

    std::vector<std::uint8_t> keyCipher(keyLength);
    for (std::size_t i = 0; i < keyLength; ++i)
        keyCipher[i] = static_cast<std::uint8_t>(input[offset + i] ^ 0x64);
    offset += keyLength;

    AES_ctx aes;
    AES_init_ctx(&aes, kCoreKey.data());
    for (std::size_t i = 0; i < keyCipher.size(); i += 16)
        AES_ECB_decrypt(&aes, keyCipher.data() + i);

    std::size_t plainLength = keyCipher.size();
    const std::uint8_t padding = plainLength ? keyCipher[plainLength - 1] : 0;
    if (padding == 0 || padding > 16 || padding > plainLength)
        return failure(kgm::Status::InvalidHeader, "NCM 密钥解密失败");
    plainLength -= padding;
    if (plainLength <= kKeyPrefixLength)
        return failure(kgm::Status::InvalidHeader, "NCM 密钥内容无效");

    const std::uint8_t *keyData = keyCipher.data() + kKeyPrefixLength;
    const std::size_t keyDataLength = plainLength - kKeyPrefixLength;
    if (keyDataLength == 0)
        return failure(kgm::Status::InvalidHeader, "NCM 密钥内容为空");

    std::array<std::uint8_t, 256> box{};
    std::iota(box.begin(), box.end(), std::uint8_t{0});
    std::uint8_t swap = 0;
    for (std::size_t i = 0; i < box.size(); ++i) {
        swap = static_cast<std::uint8_t>(box[i] + swap + keyData[i % keyDataLength]);
        std::swap(box[i], box[swap]);
    }

    std::array<std::uint8_t, 256> keyBox{};
    for (std::size_t i = 0; i < keyBox.size(); ++i) {
        const std::uint8_t index = static_cast<std::uint8_t>((i + 1) & 0xFF);
        const std::uint8_t si = box[index];
        const std::uint8_t sj = box[static_cast<std::uint8_t>(index + si)];
        keyBox[i] = box[static_cast<std::uint8_t>(si + sj)];
    }

    if (offset + 4 > input.size())
        return failure(kgm::Status::InvalidHeader, "NCM 元数据长度缺失");
    const std::uint32_t metaLength = readLe32(input.data() + offset);
    offset += 4;
    if (metaLength > input.size() - offset)
        return failure(kgm::Status::InvalidHeader, "NCM 元数据越界");
    offset += metaLength;

    // After metadata: 5 bytes CRC/image version, 4 bytes cover frame length,
    // 4 bytes image size, then the cover frame.
    if (offset + 13 > input.size())
        return failure(kgm::Status::InvalidHeader, "NCM 封面信息缺失");
    const std::uint32_t coverLength = readLe32(input.data() + offset + 5);
    if (coverLength > input.size() - offset - 13)
        return failure(kgm::Status::InvalidHeader, "NCM 封面数据越界");

    const std::size_t audioOffset = offset + 13 + coverLength;
    if (audioOffset >= input.size())
        return failure(kgm::Status::InvalidHeader, "NCM 音频数据为空");

    const std::size_t audioSize = input.size() - audioOffset;
    kgm::Result result;
    result.audio.resize(audioSize);

    constexpr std::size_t kChunk = 1u << 20;
    for (std::size_t base = 0; base < audioSize; base += kChunk) {
        if (cancelled && cancelled()) {
            result.status = kgm::Status::Cancelled;
            result.message = "已取消";
            result.audio.clear();
            return result;
        }
        const std::size_t count = std::min(kChunk, audioSize - base);
        for (std::size_t i = 0; i < count; ++i)
            result.audio[base + i] = static_cast<std::uint8_t>(
                input[audioOffset + base + i] ^ keyBox[(base + i) & 0xFF]);
        if (progress)
            progress(static_cast<std::uint64_t>(base + count),
                     static_cast<std::uint64_t>(audioSize));
    }

    result.format = kgm::Decryptor::sniffFormat(result.audio);
    if (result.format == kgm::Format::Unknown) {
        result.status = kgm::Status::UnsupportedFormat;
        result.message = "无法识别 NCM 解密后的音频格式";
        result.audio.clear();
        return result;
    }

    result.status = kgm::Status::Ok;
    return result;
}

} // namespace dedrm
