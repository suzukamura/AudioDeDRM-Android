// SPDX-License-Identifier: GPL-3.0-or-later
#include "androidwindow.h"

#include "appicon.h"
#include "decryptworker.h"
#include "maskloader.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <string>

namespace {

QString inputFilter()
{
    return QStringLiteral(
        "音频文件 (*.kgm *.kgma *.vpr *.kpm *.kgm.* *.kgma.* *.vpr.* *.kpm.* "
        "*.ncm *.qmc0 *.qmc2 *.qmc3 *.qmcflac *.qmcogg *.tkm "
        "*.mflac *.mflac0 *.mgg *.mgg0 *.mgg1 *.mggl *.bkcmp3 *.bkcflac *.bkcogg "
        "*.bin *.mp4 *.m4a);;所有文件 (*)");
}

QString safeFileName(QString name, int sequence)
{
    name = QUrl::fromPercentEncoding(name.toUtf8());
    name = QFileInfo(name).fileName().trimmed();
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral(".."))
        name = QStringLiteral("input-%1.bin").arg(sequence);
    return name;
}

} // namespace

AndroidWindow::AndroidWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("音频解锁工具"));
    setWindowIcon(makeAppIcon());

    std::string error;
    m_mask = loadEmbeddedMask(&error);
    if (!m_mask) {
        m_status = new QLabel(tr("初始化失败：%1").arg(QString::fromStdString(error)), this);
        setCentralWidget(m_status);
        return;
    }

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    auto *title = new QLabel(tr("音频解锁工具"), central);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 6);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    auto *hint = new QLabel(
        tr("支持 KGM / NCM / QMC / 汽水音乐。文件在本机解密，输出保存在应用目录，"
           "完成后可分享。"),
        central);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_list = new QListWidget(central);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setAlternatingRowColors(true);
    layout->addWidget(m_list, 1);

    auto *keyRow = new QHBoxLayout;
    keyRow->addWidget(new QLabel(tr("汽水密钥："), central));
    m_qishuiKey = new QLineEdit(central);
    m_qishuiKey->setPlaceholderText(tr("PlayAuth 或 32 位 hex（仅汽水文件）"));
    m_qishuiKey->setClearButtonEnabled(true);
    keyRow->addWidget(m_qishuiKey, 1);
    layout->addLayout(keyRow);

    auto *fileButtons = new QHBoxLayout;
    m_addButton = new QPushButton(tr("选择文件"), central);
    m_clearButton = new QPushButton(tr("清空"), central);
    fileButtons->addWidget(m_addButton, 1);
    fileButtons->addWidget(m_clearButton);
    layout->addLayout(fileButtons);

    m_startButton = new QPushButton(tr("开始解锁"), central);
    m_startButton->setMinimumHeight(44);
    layout->addWidget(m_startButton);

    m_progress = new QProgressBar(central);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    layout->addWidget(m_progress);

    m_shareButton = new QPushButton(tr("分享结果"), central);
    m_shareButton->setEnabled(false);
    layout->addWidget(m_shareButton);

    m_status = new QLabel(tr("就绪"), central);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);

    setCentralWidget(central);

    connect(m_addButton, &QPushButton::clicked, this, &AndroidWindow::addFile);
    connect(m_clearButton, &QPushButton::clicked, this, &AndroidWindow::clearFiles);
    connect(m_startButton, &QPushButton::clicked, this, &AndroidWindow::startDecrypt);
    connect(m_shareButton, &QPushButton::clicked, this, &AndroidWindow::shareOutput);
    updateUi();
}

AndroidWindow::~AndroidWindow()
{
    if (m_thread && m_thread->isRunning()) {
        m_thread->quit();
        m_thread->wait(3000);
    }
}

void AndroidWindow::addFile()
{
    if (m_busy)
        return;
    const QString source = QFileDialog::getOpenFileName(this, tr("选择加密音频"), QString(),
                                                        inputFilter());
    if (source.isEmpty())
        return;
    const QString local = copyToCache(source);
    if (local.isEmpty())
        return;
    m_files << local;
    m_list->addItem(QFileInfo(local).fileName());
    m_status->setText(tr("已添加 %1 个文件").arg(m_files.size()));
    updateUi();
}

QString AndroidWindow::copyToCache(const QString &source)
{
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                           + QStringLiteral("/inputs");
    if (!QDir().mkpath(cacheDir)) {
        m_status->setText(tr("无法创建缓存目录"));
        return {};
    }

    QString name = QFileInfo(source).fileName();
    if (name.isEmpty())
        name = QUrl(source).fileName();
    name = safeFileName(name, ++m_inputSequence);

    QString target = QDir(cacheDir).filePath(name);
    int suffix = 2;
    while (QFile::exists(target)) {
        const QFileInfo existing(target);
        target = QDir(cacheDir).filePath(
            existing.completeBaseName() + QStringLiteral("-%1.").arg(suffix++)
            + existing.suffix());
    }

    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        m_status->setText(tr("无法读取文件：%1").arg(input.errorString()));
        return {};
    }
    QFile output(target);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_status->setText(tr("无法写入缓存：%1").arg(output.errorString()));
        return {};
    }
    while (!input.atEnd()) {
        const QByteArray chunk = input.read(1 << 20);
        if (chunk.isEmpty() && input.error() != QFileDevice::NoError) {
            m_status->setText(tr("读取失败：%1").arg(input.errorString()));
            output.remove();
            return {};
        }
        if (output.write(chunk) != chunk.size()) {
            m_status->setText(tr("写入失败：%1").arg(output.errorString()));
            output.remove();
            return {};
        }
    }
    return target;
}

void AndroidWindow::clearFiles()
{
    if (m_busy)
        return;
    m_files.clear();
    m_list->clear();
    m_lastOutput.clear();
    m_shareButton->setEnabled(false);
    m_status->setText(tr("就绪"));
    updateUi();
}

void AndroidWindow::startDecrypt()
{
    if (m_busy || m_files.isEmpty())
        return;
    if (!m_mask) {
        m_status->setText(tr("解码表未加载"));
        return;
    }

    const QString outputDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                            + QStringLiteral("/outputs");
    if (!QDir().mkpath(outputDir)) {
        m_status->setText(tr("无法创建输出目录"));
        return;
    }

    m_lastOutput.clear();
    m_shareButton->setEnabled(false);
    m_progress->setValue(0);
    setBusy(true);
    m_status->setText(tr("准备解密…"));

    m_worker = new DecryptWorker(m_mask);
    m_thread = new QThread(this);
    m_worker->moveToThread(m_thread);

    DecryptWorker *worker = m_worker;
    const QStringList files = m_files;
    const QString key = m_qishuiKey->text().trimmed();
    connect(m_thread, &QThread::started, worker,
            [worker, files, outputDir, key] {
                worker->run(files, outputDir, false, true, key);
            });
    connect(worker, &DecryptWorker::fileProgress, this,
            [this](int, int percent) { m_progress->setValue(percent); });
    connect(worker, &DecryptWorker::fileFinished, this,
            &AndroidWindow::onFileFinished);
    connect(worker, &DecryptWorker::finished, this, &AndroidWindow::onAllFinished);
    connect(worker, &DecryptWorker::finished, m_thread, &QThread::quit);
    connect(m_thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, this, [this] {
        m_thread->deleteLater();
        m_thread = nullptr;
        m_worker = nullptr;
        setBusy(false);
    });
    m_thread->start();
}

void AndroidWindow::onFileFinished(int, bool ok, const QString &message,
                                   const QString &outputPath)
{
    if (ok) {
        m_lastOutput = outputPath;
        m_status->setText(tr("完成：%1").arg(QFileInfo(outputPath).fileName()));
    } else {
        m_status->setText(tr("失败：%1").arg(message));
    }
}

void AndroidWindow::onAllFinished(int successCount, int failureCount, qint64)
{
    m_progress->setValue(100);
    m_status->setText(tr("完成：成功 %1 个，失败 %2 个").arg(successCount).arg(failureCount));
    m_shareButton->setEnabled(!m_lastOutput.isEmpty());
}

void AndroidWindow::shareOutput()
{
    if (m_lastOutput.isEmpty())
        return;
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(m_lastOutput)))
        m_status->setText(tr("无法打开/分享输出文件"));
}

void AndroidWindow::setBusy(bool busy)
{
    m_busy = busy;
    m_addButton->setEnabled(!busy);
    m_clearButton->setEnabled(!busy);
    m_startButton->setEnabled(!busy && !m_files.isEmpty());
    m_qishuiKey->setEnabled(!busy);
}

void AndroidWindow::updateUi()
{
    m_startButton->setEnabled(!m_busy && !m_files.isEmpty());
    m_clearButton->setEnabled(!m_busy && !m_files.isEmpty());
    m_shareButton->setEnabled(!m_busy && !m_lastOutput.isEmpty());
}
