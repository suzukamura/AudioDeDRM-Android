// SPDX-License-Identifier: GPL-3.0-or-later
//
// QMC decryption, ported from unlock-music:
//   src/decrypt/qmc.ts, qmc_cipher.ts, qmc_key.ts
//   src/utils/tea.ts
// MIT License, Copyright (c) 2019-2021 MengYX.
// TEA implementation follows golang.org/x/crypto/tea (BSD-3-Clause).
#include "core/qmc/qmcdecryptor.h"

#include "core/qmc/qmc_tables.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace dedrm {
namespace qmc {
namespace {

constexpr std::uint32_t kTeaDelta = 0x9E3779B9u;
constexpr std::size_t kFirstSegmentSize = 0x80;
constexpr std::size_t kSegmentSize = 5120;

std::uint32_t readBe32(const std::uint8_t *p) noexcept
{
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16)
         | (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

std::uint32_t readLe32(const std::uint8_t *p) noexcept
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

int base64Value(std::uint8_t c) noexcept
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '+' || c == '-')
        return 62;
    if (c == '/' || c == '_')
        return 63;
    if (c == '=')
        return -2;
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
        return -3;
    return -1;
}

std::vector<std::uint8_t> base64Decode(std::span<const std::uint8_t> input)
{
    std::vector<std::uint8_t> output;
    output.reserve(input.size() * 3 / 4);
    std::uint32_t buffer = 0;
    int bits = -8;
    for (std::uint8_t c : input) {
        const int value = base64Value(c);
        if (value == -3)
            continue;
        if (value == -2)
            break;
        if (value < 0)
            throw std::invalid_argument("invalid base64");
        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 0) {
            output.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return output;
}

std::uint8_t simpleMakeKey(int index)
{
    const double value = std::tan(106.0 + index * 0.1);
    return static_cast<std::uint8_t>(static_cast<int>(std::abs(value) * 100.0) & 0xFF);
}

class Tea
{
public:
    explicit Tea(const std::uint8_t *key, unsigned rounds = 32)
    {
        k0_ = readBe32(key);
        k1_ = readBe32(key + 4);
        k2_ = readBe32(key + 8);
        k3_ = readBe32(key + 12);
        rounds_ = rounds;
    }

    void decrypt(std::uint8_t *block) const
    {
        std::uint32_t v0 = readBe32(block);
        std::uint32_t v1 = readBe32(block + 4);
        std::uint32_t sum = kTeaDelta * (rounds_ / 2);
        for (unsigned i = 0; i < rounds_ / 2; ++i) {
            v1 -= ((v0 << 4) + k2_) ^ (v0 + sum) ^ ((v0 >> 5) + k3_);
            v0 -= ((v1 << 4) + k0_) ^ (v1 + sum) ^ ((v1 >> 5) + k1_);
            sum -= kTeaDelta;
        }
        block[0] = static_cast<std::uint8_t>(v0 >> 24);
        block[1] = static_cast<std::uint8_t>(v0 >> 16);
        block[2] = static_cast<std::uint8_t>(v0 >> 8);
        block[3] = static_cast<std::uint8_t>(v0);
        block[4] = static_cast<std::uint8_t>(v1 >> 24);
        block[5] = static_cast<std::uint8_t>(v1 >> 16);
        block[6] = static_cast<std::uint8_t>(v1 >> 8);
        block[7] = static_cast<std::uint8_t>(v1);
    }

private:
    std::uint32_t k0_ = 0;
    std::uint32_t k1_ = 0;
    std::uint32_t k2_ = 0;
    std::uint32_t k3_ = 0;
    unsigned rounds_ = 32;
};

std::vector<std::uint8_t> decryptTencentTea(std::span<const std::uint8_t> input,
                                            const std::uint8_t *teaKey)
{
    if (input.size() % 8 != 0 || input.size() < 16)
        throw std::invalid_argument("invalid tencent tea input");

    const Tea tea(teaKey, 32);
    std::array<std::uint8_t, 8> current{};
    std::memcpy(current.data(), input.data(), 8);
    tea.decrypt(current.data());

    const std::size_t padding = current[0] & 0x07;
    constexpr std::size_t kSaltLength = 2;
    constexpr std::size_t kZeroLength = 7;
    if (input.size() < 1 + padding + kSaltLength + kZeroLength)
        throw std::invalid_argument("invalid tencent tea padding");

    const std::size_t outputLength =
        input.size() - 1 - padding - kSaltLength - kZeroLength;
    std::vector<std::uint8_t> output(outputLength);

    std::array<std::uint8_t, 8> previous{};
    std::array<std::uint8_t, 8> block{};
    std::memcpy(block.data(), input.data(), 8);

    std::size_t position = 8;
    std::size_t index = 1 + padding;

    auto cryptBlock = [&] {
        previous = block;
        if (position + 8 > input.size())
            throw std::invalid_argument("truncated tencent tea data");
        std::memcpy(block.data(), input.data() + position, 8);
        for (std::size_t j = 0; j < 8; ++j)
            current[j] ^= block[j];
        tea.decrypt(current.data());
        position += 8;
        index = 0;
    };

    for (std::size_t i = 1; i <= kSaltLength;) {
        if (index < 8) {
            ++index;
            ++i;
        } else {
            cryptBlock();
        }
    }

    std::size_t outputPosition = 0;
    while (outputPosition < outputLength) {
        if (index < 8) {
            output[outputPosition] =
                static_cast<std::uint8_t>(current[index] ^ previous[index]);
            ++outputPosition;
            ++index;
        } else {
            cryptBlock();
        }
    }

    for (std::size_t i = 1; i <= kZeroLength; ++i) {
        if (current[index] != previous[index])
            throw std::invalid_argument("tencent tea zero check failed");
    }

    return output;
}

class Cipher
{
public:
    virtual ~Cipher() = default;
    virtual void decrypt(std::uint8_t *data, std::size_t size, std::size_t offset) = 0;
};

class StaticCipher final : public Cipher
{
public:
    void decrypt(std::uint8_t *data, std::size_t size, std::size_t offset) override
    {
        for (std::size_t i = 0; i < size; ++i) {
            std::size_t position = offset + i;
            if (position > 0x7FFF)
                position %= 0x7FFF;
            data[i] ^= kStaticCipherBox[(position * position + 27) & 0xFF];
        }
    }
};

class MapCipher final : public Cipher
{
public:
    explicit MapCipher(std::vector<std::uint8_t> key) : key_(std::move(key))
    {
        if (key_.empty())
            throw std::invalid_argument("empty qmc map key");
    }

    void decrypt(std::uint8_t *data, std::size_t size, std::size_t offset) override
    {
        for (std::size_t i = 0; i < size; ++i) {
            std::size_t position = offset + i;
            if (position > 0x7FFF)
                position %= 0x7FFF;
            const std::uint64_t square =
                static_cast<std::uint64_t>(position) * static_cast<std::uint64_t>(position);
            const std::size_t index =
                static_cast<std::size_t>((square + 71214) % key_.size());
            data[i] ^= rotate(key_[index], static_cast<unsigned>(index & 0x07));
        }
    }

private:
    static std::uint8_t rotate(std::uint8_t value, unsigned bits)
    {
        const unsigned amount = (bits + 4) % 8;
        const unsigned left = static_cast<unsigned>(value) << amount;
        const unsigned right = static_cast<unsigned>(value) >> amount;
        return static_cast<std::uint8_t>((left | right) & 0xFF);
    }

    std::vector<std::uint8_t> key_;
};

class Rc4Cipher final : public Cipher
{
public:
    explicit Rc4Cipher(std::vector<std::uint8_t> key)
        : key_(std::move(key)), n_(key_.size())
    {
        if (key_.empty())
            throw std::invalid_argument("empty qmc rc4 key");
        seed_.resize(n_);
        std::iota(seed_.begin(), seed_.end(), std::uint8_t{0});
        std::size_t j = 0;
        for (std::size_t i = 0; i < n_; ++i) {
            j = (seed_[i] + j + key_[i % n_]) % n_;
            std::swap(seed_[i], seed_[j]);
        }

        hash_ = 1;
        for (std::uint8_t value : key_) {
            if (value == 0)
                continue;
            const std::uint32_t next =
                static_cast<std::uint32_t>(hash_ * static_cast<std::uint32_t>(value));
            if (next == 0 || next <= hash_)
                break;
            hash_ = next;
        }
    }

    void decrypt(std::uint8_t *data, std::size_t size, std::size_t offset) override
    {
        std::size_t toProcess = size;
        std::size_t processed = 0;

        auto postProcess = [&](std::size_t length) {
            toProcess -= length;
            processed += length;
            offset += length;
        };

        if (offset < kFirstSegmentSize) {
            const std::size_t length = std::min(size, kFirstSegmentSize - offset);
            firstSegment(data, length, offset);
            postProcess(length);
            if (toProcess == 0)
                return;
        }

        if (offset % kSegmentSize != 0) {
            const std::size_t length =
                std::min(kSegmentSize - (offset % kSegmentSize), toProcess);
            segment(data + processed, length, offset);
            postProcess(length);
            if (toProcess == 0)
                return;
        }

        while (toProcess > kSegmentSize) {
            segment(data + processed, kSegmentSize, offset);
            postProcess(kSegmentSize);
        }
        if (toProcess > 0)
            segment(data + processed, toProcess, offset);
    }

private:
    void firstSegment(std::uint8_t *data, std::size_t size, std::size_t offset)
    {
        for (std::size_t i = 0; i < size; ++i)
            data[i] ^= key_[segmentKey(offset + i)];
    }

    void segment(std::uint8_t *data, std::size_t size, std::size_t offset)
    {
        std::vector<std::uint8_t> s = seed_;
        const std::size_t skip =
            (offset % kSegmentSize) + segmentKey(offset / kSegmentSize);
        std::size_t j = 0;
        std::size_t k = 0;
        for (std::int64_t i = -static_cast<std::int64_t>(skip);
             i < static_cast<std::int64_t>(size); ++i) {
            j = (j + 1) % n_;
            k = (s[j] + k) % n_;
            std::swap(s[k], s[j]);
            if (i >= 0)
                data[i] ^= s[(s[j] + s[k]) % n_];
        }
    }

    std::size_t segmentKey(std::size_t id) const
    {
        const std::uint8_t seed = key_[id % n_];
        if (seed == 0)
            return 0;
        const double value = std::floor(
            (static_cast<double>(hash_) / (static_cast<double>(id + 1) * seed)) * 100.0);
        if (!std::isfinite(value))
            return 0;
        return static_cast<std::size_t>(value) % n_;
    }

    std::vector<std::uint8_t> key_;
    std::vector<std::uint8_t> seed_;
    std::size_t n_ = 0;
    std::uint32_t hash_ = 0;
};

std::unique_ptr<Cipher> makeCipher(const std::vector<std::uint8_t> &key)
{
    if (key.size() > 300)
        return std::make_unique<Rc4Cipher>(key);
    return std::make_unique<MapCipher>(key);
}

struct FileLayout
{
    std::size_t audioSize = 0;
    std::vector<std::uint8_t> rawKey;
    bool staticCipher = false;
};

FileLayout parseQmcFile(std::span<const std::uint8_t> input)
{
    if (input.size() < 4)
        throw std::invalid_argument("qmc file too small");

    FileLayout layout;
    const bool qtag = input[input.size() - 4] == 'Q' && input[input.size() - 3] == 'T'
                   && input[input.size() - 2] == 'a' && input[input.size() - 1] == 'g';

    if (qtag) {
        if (input.size() < 8)
            throw std::invalid_argument("truncated qtag");
        const std::uint32_t keySize = readBe32(input.data() + input.size() - 8);
        if (keySize > input.size() - 8)
            throw std::invalid_argument("invalid qtag key size");
        layout.audioSize = input.size() - keySize - 8;
        const std::uint8_t *keyStart = input.data() + layout.audioSize;
        const std::uint8_t *keyEnd = input.data() + input.size() - 8;
        const std::uint8_t *comma = std::find(keyStart, keyEnd, static_cast<std::uint8_t>(','));
        if (comma == keyEnd)
            throw std::invalid_argument("qtag key separator missing");
        layout.rawKey.assign(keyStart, comma);
    } else {
        const std::uint32_t keySize = readLe32(input.data() + input.size() - 4);
        if (keySize < 0x300 && keySize <= input.size() - 4) {
            layout.audioSize = input.size() - keySize - 4;
            layout.rawKey.assign(input.data() + layout.audioSize,
                                 input.data() + input.size() - 4);
        } else {
            layout.audioSize = input.size();
            layout.staticCipher = true;
        }
    }

    if (layout.audioSize == 0 || layout.audioSize > input.size())
        throw std::invalid_argument("invalid qmc audio size");
    return layout;
}

} // namespace

std::vector<std::uint8_t> deriveKey(std::span<const std::uint8_t> rawKey)
{
    const std::vector<std::uint8_t> decoded = base64Decode(rawKey);
    if (decoded.size() < 16)
        throw std::invalid_argument("qmc key is too short");

    std::array<std::uint8_t, 16> teaKey{};
    for (int i = 0; i < 8; ++i) {
        teaKey[static_cast<std::size_t>(i) * 2] = simpleMakeKey(i);
        teaKey[static_cast<std::size_t>(i) * 2 + 1] = decoded[static_cast<std::size_t>(i)];
    }

    const std::vector<std::uint8_t> tail = decryptTencentTea(
        std::span<const std::uint8_t>(decoded.data() + 8, decoded.size() - 8), teaKey.data());

    std::vector<std::uint8_t> result(decoded.begin(), decoded.begin() + 8);
    result.insert(result.end(), tail.begin(), tail.end());
    return result;
}

void decryptData(std::span<const std::uint8_t> rawKey, std::span<std::uint8_t> data)
{
    if (rawKey.empty())
        throw std::invalid_argument("empty qmc key");
    std::unique_ptr<Cipher> cipher = makeCipher(deriveKey(rawKey));
    cipher->decrypt(data.data(), data.size(), 0);
}

} // namespace qmc

kgm::Result QmcDecryptor::decrypt(std::span<const std::uint8_t> input,
                                  const kgm::ProgressFn &progress,
                                  const kgm::CancelFn &cancelled) const
{
    kgm::Result result;
    if (cancelled && cancelled()) {
        result.status = kgm::Status::Cancelled;
        result.message = "已取消";
        return result;
    }

    try {
        const qmc::FileLayout layout = qmc::parseQmcFile(input);
        std::vector<std::uint8_t> audio(input.begin(),
                                        input.begin() + static_cast<std::ptrdiff_t>(layout.audioSize));
        if (layout.staticCipher) {
            qmc::StaticCipher cipher;
            cipher.decrypt(audio.data(), audio.size(), 0);
        } else {
            auto cipher = qmc::makeCipher(qmc::deriveKey(layout.rawKey));
            cipher->decrypt(audio.data(), audio.size(), 0);
        }

        if (cancelled && cancelled()) {
            result.status = kgm::Status::Cancelled;
            result.message = "已取消";
            return result;
        }

        result.audio = std::move(audio);
        result.format = kgm::Decryptor::sniffFormat(result.audio);
        if (result.format == kgm::Format::Unknown) {
            result.status = kgm::Status::UnsupportedFormat;
            result.message = "无法识别 QMC 解密后的音频格式（密钥可能无效）";
            result.audio.clear();
            return result;
        }
        result.status = kgm::Status::Ok;
        if (progress)
            progress(result.audio.size(), result.audio.size());
        return result;
    } catch (const std::exception &error) {
        result.status = kgm::Status::InvalidHeader;
        result.message = std::string("QMC 解密失败：") + error.what();
        return result;
    }
}

} // namespace dedrm
