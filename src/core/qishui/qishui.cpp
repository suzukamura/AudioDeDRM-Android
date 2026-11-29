// SPDX-License-Identifier: GPL-3.0-or-later
//
// Qishui Music CENC MP4 decryption.
// Ported from 520Qiuyu/qishui-decrypt-tool (MIT), lib/cenc.js and
// lib/decode-spade.js.  Copyright (c) 2026 qiuyu.
// The source project only supplies the algorithm; this implementation is
// independent C++.
#include "core/qishui/qishui.h"

extern "C" {
#include "tiny-aes-c/aes.h"
}

#include <algorithm>
#include <cctype>
#include <cstring>
#include <optional>
#include <vector>

namespace dedrm::qishui {
namespace {

struct Box
{
    std::string type;
    std::size_t start = 0;
    std::size_t size = 0;
    std::size_t header = 8;
    std::size_t dataStart = 0;
    std::size_t dataEnd = 0;
};

std::uint32_t readBe32(const std::uint8_t *p) noexcept
{
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16)
         | (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

std::uint64_t readBe64(const std::uint8_t *p) noexcept
{
    return (static_cast<std::uint64_t>(readBe32(p)) << 32) | readBe32(p + 4);
}

bool readBoxes(std::span<const std::uint8_t> data, std::size_t start, std::size_t end,
               std::vector<Box> &out)
{
    if (start > end || end > data.size())
        return false;
    std::size_t p = start;
    while (p + 8 <= end) {
        std::uint64_t size = readBe32(data.data() + p);
        const std::size_t header = size == 1 ? 16 : 8;
        if (size == 1) {
            if (p + 16 > end)
                break;
            size = readBe64(data.data() + p + 8);
        } else if (size == 0) {
            size = end - p;
        }
        if (size < header || size > end - p)
            break;
        Box box;
        box.type.assign(reinterpret_cast<const char *>(data.data() + p + 4), 4);
        box.start = p;
        box.size = static_cast<std::size_t>(size);
        box.header = header;
        box.dataStart = p + header;
        box.dataEnd = p + static_cast<std::size_t>(size);
        out.push_back(box);
        p += static_cast<std::size_t>(size);
    }
    return !out.empty();
}

const Box *findBox(const std::vector<Box> &boxes, std::string_view type)
{
    for (const Box &box : boxes) {
        if (box.type == type)
            return &box;
    }
    return nullptr;
}

std::vector<Box> children(std::span<const std::uint8_t> data, const Box &parent)
{
    std::vector<Box> boxes;
    readBoxes(data, parent.dataStart, parent.dataEnd, boxes);
    return boxes;
}

std::optional<Box> findChild(std::span<const std::uint8_t> data, const Box &parent,
                            std::string_view type)
{
    const std::vector<Box> boxes = children(data, parent);
    if (const Box *box = findBox(boxes, type))
        return *box;
    return std::nullopt;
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

std::vector<std::uint8_t> base64Decode(std::string_view input)
{
    std::vector<std::uint8_t> output;
    output.reserve(input.size() * 3 / 4);
    std::uint32_t buffer = 0;
    int bits = -8;
    for (unsigned char c : input) {
        const int value = base64Value(c);
        if (value == -3)
            continue;
        if (value == -2)
            break;
        if (value < 0)
            return {};
        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 0) {
            output.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return output;
}

unsigned popcount(std::size_t value) noexcept
{
    unsigned count = 0;
    while (value) {
        count += value & 1u;
        value >>= 1;
    }
    return count;
}

int base36Value(std::uint8_t value) noexcept
{
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'a' && value <= 'z')
        return value - 'a' + 10;
    return 0xFF;
}

KeyResult keyError(std::string message)
{
    KeyResult result;
    result.error = std::move(message);
    return result;
}

std::string trim(std::string_view text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
        --end;
    return std::string(text.substr(begin, end - begin));
}

bool parseHexKey(std::string_view text, std::array<std::uint8_t, 16> &key)
{
    if (text.size() != 32)
        return false;
    for (std::size_t i = 0; i < 16; ++i) {
        const auto hex = [](char c) -> int {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return -1;
        };
        const int high = hex(text[i * 2]);
        const int low = hex(text[i * 2 + 1]);
        if (high < 0 || low < 0)
            return false;
        key[i] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return true;
}

void incrementCounter(std::uint8_t *counter) noexcept
{
    for (int i = 15; i >= 0; --i) {
        if (++counter[i] != 0)
            break;
    }
}

void decryptCtr(std::span<std::uint8_t> output, std::span<const std::uint8_t> iv,
                const std::array<std::uint8_t, 16> &key)
{
    AES_ctx aes;
    AES_init_ctx(&aes, key.data());
    std::uint8_t counter[16]{};
    std::memcpy(counter, iv.data(), std::min<std::size_t>(iv.size(), 16));

    std::size_t offset = 0;
    while (offset < output.size()) {
        std::uint8_t stream[16];
        std::memcpy(stream, counter, sizeof(stream));
        AES_ECB_encrypt(&aes, stream);
        const std::size_t count = std::min<std::size_t>(16, output.size() - offset);
        for (std::size_t i = 0; i < count; ++i)
            output[offset + i] ^= stream[i];
        incrementCounter(counter);
        offset += count;
    }
}

bool findCodec(std::span<const std::uint8_t> data, const Box &stsd, std::string &codec,
               std::size_t &encaOffset)
{
    const std::uint8_t *begin = data.data() + stsd.dataStart;
    const std::uint8_t *end = data.data() + stsd.dataEnd;
    const auto *found = std::search(begin, end, reinterpret_cast<const std::uint8_t *>("enca"),
                                    reinterpret_cast<const std::uint8_t *>("enca") + 4);
    if (found == end)
        return false;
    encaOffset = static_cast<std::size_t>(found - data.data());
    const std::uint8_t *innerBegin = found + 8;
    const auto *flac = std::search(innerBegin, end, reinterpret_cast<const std::uint8_t *>("dfLa"),
                                   reinterpret_cast<const std::uint8_t *>("dfLa") + 4);
    codec = flac != end ? "fLaC" : "mp4a";
    return true;
}

kgm::Result failure(std::string message)
{
    kgm::Result result;
    result.status = kgm::Status::InvalidHeader;
    result.message = std::move(message);
    return result;
}

} // namespace

bool looksLikeCenc(std::span<const std::uint8_t> data) noexcept
{
    if (data.size() < 16 || std::memcmp(data.data() + 4, "ftyp", 4) != 0)
        return false;
    const auto contains = [&](const char *needle) {
        return std::search(data.begin(), data.end(), needle, needle + 4) != data.end();
    };
    return contains("enca") && contains("senc");
}

KeyResult decodePlayAuth(std::string_view playAuth)
{
    const std::string text = trim(playAuth);
    const std::vector<std::uint8_t> bytes = base64Decode(text);
    if (bytes.size() < 3)
        return keyError("PlayAuth 太短");

    const int padding = (static_cast<int>(bytes[0]) ^ bytes[1] ^ bytes[2]) - 48;
    if (padding < 0 || static_cast<std::size_t>(padding) + 2 > bytes.size())
        return keyError("PlayAuth padding 无效");

    const std::size_t innerLength = bytes.size() - static_cast<std::size_t>(padding) - 1;
    const std::uint8_t *inner = bytes.data() + 1;
    std::vector<std::uint8_t> decrypted(innerLength);
    for (std::size_t i = 0; i < innerLength; ++i) {
        const std::uint8_t chain = i < 2 ? (i == 0 ? 0xFA : 0x55) : inner[i - 2];
        int raw = (static_cast<int>(inner[i]) ^ chain) - static_cast<int>(popcount(i)) - 0x15;
        raw %= 255;
        if (raw < 0)
            raw += 255;
        decrypted[i] = static_cast<std::uint8_t>(raw);
    }
    if (decrypted.empty())
        return keyError("PlayAuth 解密结果为空");

    const int length = base36Value(decrypted[0]);
    if (length < 0 || length == 0xFF)
        return keyError("PlayAuth 密钥长度无效");
    const std::size_t endIndex = 1 + (bytes.size() - static_cast<std::size_t>(padding) - 2)
                              - static_cast<std::size_t>(length);
    if (endIndex <= 1 || endIndex > decrypted.size())
        return keyError("PlayAuth 密钥越界");

    const std::string keyText(reinterpret_cast<const char *>(decrypted.data() + 1),
                             endIndex - 1);
    KeyResult result;
    if (!parseHexKey(keyText, result.key))
        return keyError("PlayAuth 解出的密钥不是 32 位 hex");
    result.ok = true;
    return result;
}

KeyResult parseKey(std::string_view text)
{
    const std::string input = trim(text);
    if (input.empty())
        return keyError("汽水音乐需要 PlayAuth 或 32 位 hex 密钥");

    KeyResult result;
    if (parseHexKey(input, result.key)) {
        result.ok = true;
        return result;
    }
    result = decodePlayAuth(input);
    if (!result.ok && result.error.empty())
        result.error = "无法解析汽水音乐密钥";
    return result;
}

kgm::Result decrypt(std::span<const std::uint8_t> input,
                    const std::array<std::uint8_t, 16> &key,
                    const kgm::ProgressFn &progress,
                    const kgm::CancelFn &cancelled)
{
    if (!looksLikeCenc(input))
        return failure("不是有效的汽水音乐 CENC MP4 文件");

    std::vector<Box> top;
    if (!readBoxes(input, 0, input.size(), top))
        return failure("MP4 box 解析失败");
    if (findBox(top, "moof"))
        return failure("暂不支持分片 MP4（moof）汽水文件");
    const Box *moov = findBox(top, "moov");
    if (!moov)
        return failure("MP4 缺少 moov");

    const std::vector<Box> moovChildren = children(input, *moov);
    Box stbl;
    bool foundStbl = false;
    for (const Box &trak : moovChildren) {
        if (trak.type != "trak")
            continue;
        const auto mdia = findChild(input, trak, "mdia");
        if (!mdia)
            continue;
        const auto minf = findChild(input, *mdia, "minf");
        if (!minf)
            continue;
        const auto candidate = findChild(input, *minf, "stbl");
        if (!candidate)
            continue;
        const std::vector<Box> stblBoxes = children(input, *candidate);
        const Box *stsd = findBox(stblBoxes, "stsd");
        if (stsd) {
            std::string codec;
            std::size_t enca = 0;
            if (findCodec(input, *stsd, codec, enca)) {
                stbl = *candidate;
                foundStbl = true;
                break;
            }
        }
    }
    if (!foundStbl)
        return failure("找不到 CENC 音频轨（enca）");

    const std::vector<Box> stblBoxes = children(input, stbl);
    const Box *stsz = findBox(stblBoxes, "stsz");
    const Box *stco = findBox(stblBoxes, "stco");
    const Box *co64 = findBox(stblBoxes, "co64");
    const Box *stsc = findBox(stblBoxes, "stsc");
    const Box *stsd = findBox(stblBoxes, "stsd");
    const Box *senc = findBox(stblBoxes, "senc");
    if (!stsz || (!stco && !co64) || !stsc || !stsd)
        return failure("MP4 缺少样本表（stsz/stco/stsc）");
    if (!senc)
        return failure("MP4 没有 senc box，可能未加密");

    if (stsz->dataStart + 12 > stsz->dataEnd)
        return failure("stsz 越界");
    const std::uint32_t fixedSize = readBe32(input.data() + stsz->dataStart + 4);
    const std::uint32_t sampleCount = readBe32(input.data() + stsz->dataStart + 8);
    std::vector<std::uint32_t> sizes;
    sizes.reserve(sampleCount);
    if (fixedSize != 0) {
        sizes.assign(sampleCount, fixedSize);
    } else {
        if (stsz->dataStart + 12 + static_cast<std::size_t>(sampleCount) * 4 > stsz->dataEnd)
            return failure("stsz 样本表越界");
        const std::uint8_t *p = input.data() + stsz->dataStart + 12;
        for (std::uint32_t i = 0; i < sampleCount; ++i, p += 4)
            sizes.push_back(readBe32(p));
    }

    const Box &chunkBox = stco ? *stco : *co64;
    const std::size_t chunkWidth = stco ? 4 : 8;
    if (chunkBox.dataStart + 8 > chunkBox.dataEnd)
        return failure("stco/co64 越界");
    const std::uint32_t chunkCount = readBe32(input.data() + chunkBox.dataStart + 4);
    if (chunkBox.dataStart + 8 + static_cast<std::size_t>(chunkCount) * chunkWidth
        > chunkBox.dataEnd)
        return failure("chunk 偏移表越界");
    std::vector<std::uint64_t> chunkOffsets;
    chunkOffsets.reserve(chunkCount);
    const std::uint8_t *cp = input.data() + chunkBox.dataStart + 8;
    for (std::uint32_t i = 0; i < chunkCount; ++i) {
        chunkOffsets.push_back(stco ? readBe32(cp) : readBe64(cp));
        cp += chunkWidth;
    }

    if (stsc->dataStart + 8 > stsc->dataEnd)
        return failure("stsc 越界");
    const std::uint32_t stscCount = readBe32(input.data() + stsc->dataStart + 4);
    if (stsc->dataStart + 8 + static_cast<std::size_t>(stscCount) * 12 > stsc->dataEnd)
        return failure("stsc 表越界");
    struct StscEntry { std::uint32_t firstChunk; std::uint32_t samplesPerChunk; };
    std::vector<StscEntry> stscEntries;
    const std::uint8_t *sp = input.data() + stsc->dataStart + 8;
    for (std::uint32_t i = 0; i < stscCount; ++i, sp += 12) {
        const std::uint32_t firstChunk = readBe32(sp);
        const std::uint32_t spc = readBe32(sp + 4);
        if (firstChunk == 0 || spc == 0)
            return failure("stsc 条目无效");
        stscEntries.push_back({firstChunk, spc});
    }
    if (stscEntries.empty())
        return failure("stsc 为空");

    struct Sample
    {
        std::uint64_t offset = 0;
        std::uint32_t size = 0;
    };
    std::vector<Sample> samples;
    samples.reserve(sampleCount);
    std::size_t sampleIndex = 0;
    for (std::uint32_t chunk = 1; chunk <= chunkCount; ++chunk) {
        std::uint32_t spc = stscEntries.front().samplesPerChunk;
        for (const StscEntry &entry : stscEntries) {
            if (chunk >= entry.firstChunk)
                spc = entry.samplesPerChunk;
        }
        std::uint64_t offset = chunkOffsets[chunk - 1];
        for (std::uint32_t i = 0; i < spc && sampleIndex < sizes.size(); ++i) {
            samples.push_back({offset, sizes[sampleIndex]});
            offset += sizes[sampleIndex];
            ++sampleIndex;
        }
    }
    if (samples.size() != sizes.size())
        return failure("样本数量与 stsz 不一致");

    if (senc->dataStart + 8 > senc->dataEnd)
        return failure("senc 越界");
    const std::uint8_t sencVersion = input[senc->dataStart];
    std::uint32_t sencFlags = readBe32(input.data() + senc->dataStart) & 0x00FFFFFFu;
    const std::uint32_t sencCount = readBe32(input.data() + senc->dataStart + 4);
    const std::size_t ivSize = sencVersion == 1 ? 16 : 8;
    const std::uint8_t *ivp = input.data() + senc->dataStart + 8;
    const std::uint8_t *ivEnd = input.data() + senc->dataEnd;
    if (sencCount != samples.size())
        return failure("senc IV 数量与样本数量不一致");

    std::vector<std::vector<std::uint8_t>> ivs;
    ivs.reserve(sencCount);
    for (std::uint32_t i = 0; i < sencCount; ++i) {
        if (ivp + ivSize > ivEnd)
            return failure("senc IV 越界");
        ivs.emplace_back(ivp, ivp + ivSize);
        ivp += ivSize;
        if (sencFlags & 0x02) {
            if (ivp + 2 > ivEnd)
                return failure("senc subsample 越界");
            const std::uint16_t subCount = static_cast<std::uint16_t>((ivp[0] << 8) | ivp[1]);
            ivp += 2;
            if (ivp + static_cast<std::size_t>(subCount) * 6 > ivEnd)
                return failure("senc subsample 越界");
            ivp += static_cast<std::size_t>(subCount) * 6;
        }
    }

    std::string codec;
    std::size_t encaOffset = 0;
    if (!findCodec(input, *stsd, codec, encaOffset))
        return failure("stsd 中找不到 enca");

    kgm::Result result;
    result.audio.assign(input.begin(), input.end());
    if (codec == "fLaC") {
        std::memcpy(result.audio.data() + encaOffset, "fLaC", 4);
    } else {
        std::memcpy(result.audio.data() + encaOffset, "mp4a", 4);
    }

    constexpr std::size_t kChunkSamples = 64;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (cancelled && (i % kChunkSamples == 0) && cancelled()) {
            result.status = kgm::Status::Cancelled;
            result.message = "已取消";
            result.audio.clear();
            return result;
        }
        const Sample &sample = samples[i];
        if (sample.offset > result.audio.size() || sample.size > result.audio.size() - sample.offset)
            return failure("样本偏移越界");
        std::span<std::uint8_t> sampleData(result.audio.data() + sample.offset, sample.size);
        decryptCtr(sampleData, ivs[i], key);
        if (progress && (i % kChunkSamples == 0 || i + 1 == samples.size())) {
            progress(static_cast<std::uint64_t>(i + 1),
                     static_cast<std::uint64_t>(samples.size()));
        }
    }

    result.format = kgm::Decryptor::sniffFormat(result.audio);
    if (result.format == kgm::Format::Unknown) {
        result.status = kgm::Status::UnsupportedFormat;
        result.message = "无法识别汽水解密后的音频格式";
        result.audio.clear();
        return result;
    }
    result.status = kgm::Status::Ok;
    return result;
}

} // namespace dedrm::qishui
