// SPDX-License-Identifier: GPL-3.0-or-later
#include "decryptworker.h"

#include "core/container.h"
#include "core/kgmdecryptor.h"
#include "core/ncm/ncmdecryptor.h"
#include "core/qmc/qmcdecryptor.h"
#include "core/qishui/qishui.h"
#include "pathutils.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <span>
#include <string>

namespace {

QString qishuiKeyText(const QString &path, const QString &globalKey)
{
    const QString trimmed = globalKey.trimmed();
    if (!trimmed.isEmpty())
        return trimmed;
    for (const QString &suffix : {QStringLiteral(".key"), QStringLiteral(".playauth")}) {
        QFile keyFile(path + suffix);
        if (!keyFile.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QString text = QString::fromUtf8(keyFile.readAll()).trimmed();
        if (!text.isEmpty())
            return text;
    }
    return {};
}

} // namespace

DecryptWorker::DecryptWorker(std::shared_ptr<const kgm::MaskTable> mask, QObject *parent)
    : QObject(parent), m_mask(std::move(mask))
{
}

void DecryptWorker::run(const QStringList &files, const QString &outputDir, bool outputToSourceDir,
                        bool overwrite, const QString &qishuiKey)
{
    QElapsedTimer timer;
    timer.start();

    int successCount = 0;
    int failureCount = 0;
    const std::uint64_t maxAudio = m_mask ? m_mask->maxAudioBytes() : 0;

    for (int index = 0; index < files.size(); ++index) {
        if (m_cancel.load(std::memory_order_relaxed))
            break;

        const QString path = files.at(index);
        const QFileInfo info(path);
        emit fileStarted(index, info.fileName());

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            ++failureCount;
            emit fileFinished(index, false, tr("无法打开文件：%1").arg(file.errorString()),
                              QString());
            continue;
        }

        const qint64 fileSize = file.size();
        const QByteArray data = file.readAll();
        file.close();

        const auto *raw = reinterpret_cast<const std::uint8_t *>(data.constData());
        const std::span<const std::uint8_t> input(raw, static_cast<std::size_t>(data.size()));
        const dedrm::Container container =
            dedrm::detectContainer(input, info.fileName().toStdString());
        if (container == dedrm::Container::Unknown) {
            ++failureCount;
            emit fileFinished(index, false,
                              tr("不支持的文件格式（支持 KGM / KGMA / VPR / NCM / QMC / 汽水）"),
                              QString());
            continue;
        }
        if ((container == dedrm::Container::Kgm || container == dedrm::Container::Vpr)
            && static_cast<std::uint64_t>(fileSize) > maxAudio + 1024 * 1024) {
            ++failureCount;
            emit fileFinished(index, false, tr("KGM 文件过大，超出 64 MiB 解码上限"), QString());
            continue;
        }
        const auto progressFn = [this, index](std::uint64_t done, std::uint64_t total) {
            if (total == 0)
                return;
            const int percent = static_cast<int>((done * 100) / total);
            emit fileProgress(index, percent);
        };
        const auto cancelFn = [this] { return m_cancel.load(std::memory_order_relaxed); };

        kgm::Result result;
        switch (container) {
        case dedrm::Container::Kgm:
        case dedrm::Container::Vpr: {
            const kgm::Decryptor decryptor(m_mask);
            result = decryptor.decrypt(input, progressFn, cancelFn);
            break;
        }
        case dedrm::Container::Ncm: {
            const dedrm::NcmDecryptor decryptor;
            result = decryptor.decrypt(input, progressFn, cancelFn);
            break;
        }
        case dedrm::Container::Qmc: {
            const dedrm::QmcDecryptor decryptor;
            result = decryptor.decrypt(input, progressFn, cancelFn);
            break;
        }
        case dedrm::Container::Qishui: {
            const QString keyText = qishuiKeyText(path, qishuiKey);
            if (keyText.isEmpty()) {
                result.status = kgm::Status::InvalidHeader;
                result.message = "汽水音乐需要 PlayAuth 或 32 位 hex 密钥（界面填写，或在文件旁放置 .key）";
                break;
            }
            const dedrm::qishui::KeyResult key =
                dedrm::qishui::parseKey(keyText.toStdString());
            if (!key.ok) {
                result.status = kgm::Status::InvalidHeader;
                result.message = key.error;
                break;
            }
            result = dedrm::qishui::decrypt(input, key.key, progressFn, cancelFn);
            break;
        }
        case dedrm::Container::Unknown:
            break;
        }

        if (result.status == kgm::Status::Cancelled) {
            emit fileFinished(index, false, tr("已取消"), QString());
            break;
        }

        if (result.status != kgm::Status::Ok) {
            ++failureCount;
            emit fileFinished(index, false, QString::fromStdString(result.message), QString());
            continue;
        }

        QDir targetDir = outputToSourceDir ? info.absoluteDir() : QDir(outputDir);
        if (!targetDir.exists() && !QDir().mkpath(targetDir.absolutePath())) {
            ++failureCount;
            emit fileFinished(index, false, tr("无法创建输出目录：%1").arg(targetDir.absolutePath()),
                              QString());
            continue;
        }

        const QString extension = QString::fromLatin1(kgm::formatExtension(result.format));
        const QString baseName = util::decryptedBaseName(info.fileName());
        QString outputPath = util::uniqueFilePath(targetDir, baseName, extension, overwrite);
        // Never overwrite the input file, even when "overwrite" is enabled.
        if (QFileInfo(outputPath).absoluteFilePath() == info.absoluteFilePath()) {
            outputPath = util::uniqueFilePath(targetDir, baseName + QStringLiteral("-2"),
                                              extension, false);
        }

        QSaveFile output(outputPath);
        if (!output.open(QIODevice::WriteOnly)) {
            ++failureCount;
            emit fileFinished(index, false, tr("无法写入输出文件：%1").arg(output.errorString()),
                              QString());
            continue;
        }

        const qint64 written = output.write(reinterpret_cast<const char *>(result.audio.data()),
                                            static_cast<qint64>(result.audio.size()));
        if (written != static_cast<qint64>(result.audio.size()) || !output.commit()) {
            ++failureCount;
            emit fileFinished(index, false, tr("写入输出文件失败：%1").arg(output.errorString()),
                              QString());
            continue;
        }

        ++successCount;
        emit fileFinished(index, true, tr("完成"), outputPath);
    }

    emit finished(successCount, failureCount, timer.elapsed());
}
