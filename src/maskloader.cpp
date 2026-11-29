// SPDX-License-Identifier: GPL-3.0-or-later
#include "maskloader.h"

#include <QByteArray>
#include <QFile>

#include <span>

std::shared_ptr<const kgm::MaskTable> loadEmbeddedMask(std::string *error)
{
    QFile file(QStringLiteral(":/kgm/kgm.mask"));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = "无法打开内置 KGM 掩码资源";
        return nullptr;
    }

    const QByteArray bytes = file.readAll();
    const auto *raw = reinterpret_cast<const std::uint8_t *>(bytes.constData());
    return kgm::MaskTable::fromBytes(
        std::span<const std::uint8_t>(raw, static_cast<std::size_t>(bytes.size())), error);
}
