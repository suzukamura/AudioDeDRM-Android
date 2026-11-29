// SPDX-License-Identifier: GPL-3.0-or-later
#include "pathutils.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace util {
namespace {

const QStringList &containerTokens()
{
    static const QStringList tokens = {
        QStringLiteral("kgm"),    QStringLiteral("kgma"),   QStringLiteral("vpr"),
        QStringLiteral("kpm"),    QStringLiteral("ncm"),    QStringLiteral("qmc"),
        QStringLiteral("qmc0"),   QStringLiteral("qmc2"),   QStringLiteral("qmc3"),
        QStringLiteral("qmcflac"),QStringLiteral("qmcogg"), QStringLiteral("tkm"),
        QStringLiteral("mflac"),  QStringLiteral("mflac0"), QStringLiteral("mgg"),
        QStringLiteral("mgg0"),   QStringLiteral("mgg1"),   QStringLiteral("mggl"),
        QStringLiteral("bkcmp3"), QStringLiteral("bkcflac"),QStringLiteral("bkcogg"),
        QStringLiteral("bin"),
    };
    return tokens;
}

} // namespace

bool hasSupportedSuffix(const QString &fileName)
{
    const QString lower = fileName.toLower();
    for (const QString &token : containerTokens()) {
        if (lower.endsWith(QLatin1Char('.') + token))
            return true;
        if (lower.contains(QLatin1Char('.') + token + QLatin1Char('.')))
            return true;
    }
    return false;
}

QString decryptedBaseName(const QString &fileName)
{
    // completeBaseName() drops the real audio extension, leaving e.g.
    // "song.kgm" for "song.kgm.mp3".  Strip the container token as well.
    QString base = QFileInfo(fileName).completeBaseName();
    const qsizetype dot = base.lastIndexOf(QLatin1Char('.'));
    if (dot > 0 && containerTokens().contains(base.mid(dot + 1).toLower()))
        base.truncate(dot);

    if (base.isEmpty())
        base = QStringLiteral("audio");
    return base + QStringLiteral("-dedrm");
}

QString uniqueFilePath(const QDir &dir, const QString &baseName, const QString &extension,
                       bool overwrite)
{
    const QString stem = baseName.isEmpty() ? QStringLiteral("audio") : baseName;
    const QString preferred = dir.filePath(stem + QLatin1Char('.') + extension);
    if (overwrite)
        return preferred;

    QString path = preferred;
    int index = 2;
    while (QFileInfo::exists(path)) {
        path = dir.filePath(QStringLiteral("%1-%2.%3").arg(stem).arg(index++).arg(extension));
    }
    return path;
}

} // namespace util
