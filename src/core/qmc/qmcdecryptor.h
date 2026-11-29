// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/kgmdecryptor.h"

#include <cstdint>
#include <span>
#include <vector>

namespace dedrm {

// QQ Music / Moo / TKM QMC container (v1 and v2/QTag).
// Algorithm ported from unlock-music src/decrypt/qmc*.ts (MIT).
class QmcDecryptor
{
public:
    kgm::Result decrypt(std::span<const std::uint8_t> input,
                        const kgm::ProgressFn &progress = {},
                        const kgm::CancelFn &cancelled = {}) const;
};

namespace qmc {

// Exposed for unit tests and future reuse.
std::vector<std::uint8_t> deriveKey(std::span<const std::uint8_t> rawKey);
void decryptData(std::span<const std::uint8_t> rawKey, std::span<std::uint8_t> data);

} // namespace qmc

} // namespace dedrm
