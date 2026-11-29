// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace kgm {

// The KGM obfuscation uses a 4 MiB mask table that is indexed with
// (audioOffset >> 4).  Every byte of the table therefore covers 16 bytes of
// audio, so the default table can decode payloads of up to 64 MiB.
class MaskTable
{
public:
    static constexpr std::size_t kMinimumSize = 256;

    static std::shared_ptr<const MaskTable> fromBytes(std::span<const std::uint8_t> bytes,
                                                      std::string *error = nullptr);

    const std::uint8_t *data() const noexcept { return m_mask.data(); }
    std::size_t size() const noexcept { return m_mask.size(); }

    std::uint8_t at(std::uint64_t audioOffset) const noexcept
    {
        return m_mask[static_cast<std::size_t>(audioOffset >> 4)];
    }

    std::uint64_t maxAudioBytes() const noexcept
    {
        return static_cast<std::uint64_t>(m_mask.size()) * 16u;
    }

private:
    explicit MaskTable(std::vector<std::uint8_t> mask) : m_mask(std::move(mask)) {}

    std::vector<std::uint8_t> m_mask;
};

} // namespace kgm
