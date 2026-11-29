// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/kgmdecryptor.h"

#include <cstdint>
#include <span>

namespace dedrm {

// NetEase Cloud Music .ncm container.
// Algorithm ported from unlock-music src/decrypt/ncm.ts (MIT).
class NcmDecryptor
{
public:
    kgm::Result decrypt(std::span<const std::uint8_t> input,
                        const kgm::ProgressFn &progress = {},
                        const kgm::CancelFn &cancelled = {}) const;
};

} // namespace dedrm
