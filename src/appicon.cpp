// SPDX-License-Identifier: GPL-3.0-or-later
#include "appicon.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>
#include <QSize>
#include <QTransform>

QIcon makeAppIcon()
{
    QIcon icon;
    const int sizes[] = {16, 24, 32, 48, 64, 72, 96, 128, 256};
    for (int size : sizes) {
        icon.addFile(QStringLiteral(":/icons/audiodedrm-%1.png").arg(size), QSize(size, size));
    }
    if (!icon.availableSizes().isEmpty())
        return icon;

    // Fallback: draw the old placeholder icon if the resources are missing.
    QPixmap pixmap(256, 256);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient gradient(0, 0, 256, 256);
    gradient.setColorAt(0.0, QColor(0x5B, 0x5B, 0xF7));
    gradient.setColorAt(1.0, QColor(0x9C, 0x4D, 0xFF));
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);
    painter.drawRoundedRect(QRectF(8, 8, 240, 240), 56, 56);

    painter.setBrush(Qt::white);

    // Slanted beam connecting the two stems.
    QPolygonF beam;
    beam << QPointF(86, 58) << QPointF(178, 40) << QPointF(178, 78) << QPointF(86, 96);
    painter.drawPolygon(beam);

    // Stems.
    painter.drawRect(QRectF(84, 74, 12, 100));
    painter.drawRect(QRectF(166, 56, 12, 100));

    // Note heads (tilted ellipses).
    painter.save();
    painter.translate(76, 180);
    painter.rotate(-18);
    painter.drawEllipse(QPointF(0, 0), 30, 21);
    painter.restore();

    painter.save();
    painter.translate(158, 162);
    painter.rotate(-18);
    painter.drawEllipse(QPointF(0, 0), 30, 21);
    painter.restore();

    painter.end();
    return QIcon(pixmap);
}
