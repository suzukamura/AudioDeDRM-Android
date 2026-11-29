// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/kgmdecryptor.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace dedrm::qishui {

// 汽水音乐缓存/下载文件是标准 CENC 加密的 MP4（enca + senc）。
bool looksLikeCenc(std::span<const std::uint8_t> data) noexcept;

struct KeyResult
{
    bool ok = false;
    std::array<std::uint8_t, 16> key{};
    std::string error;
};

// Accepts either a 32-character hex key or a PlayAuth/spade_a Base64 string.
KeyResult parseKey(std::string_view text);

// Exposed for tests: PlayAuth -> 16-byte key.
KeyResult decodePlayAuth(std::string_view playAuth);

kgm::Result decrypt(std::span<const std::uint8_t> input,
                    const std::array<std::uint8_t, 16> &key,
                    const kgm::ProgressFn &progress = {},
                    const kgm::CancelFn &cancelled = {});

} // namespace dedrm::qishui
