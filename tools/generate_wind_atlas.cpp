// Procedural artwork: no external fonts, reference images or Python packages.
#include "core/wind_icon.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QTextStream>

namespace {
// Rounded, optically centred sans-serif numerals in a 30 x 48 design box.
QPainterPath digit(int value)
{
    QPainterPath p;
    switch (value) {
    case 0:
        p.addRoundedRect(QRectF(1, 0, 28, 48), 14, 14);
        break;
    case 1:
        p.moveTo(8, 8); p.lineTo(17, 0); p.lineTo(17, 48);
        p.moveTo(8, 48); p.lineTo(26, 48);
        break;
    case 2:
        p.moveTo(2, 9); p.cubicTo(7, -5, 29, -2, 29, 12);
        p.cubicTo(29, 22, 15, 28, 2, 43); p.lineTo(2, 48); p.lineTo(29, 48);
        break;
    case 3:
        p.moveTo(2, 5); p.cubicTo(12, -4, 29, -1, 29, 11);
        p.cubicTo(29, 20, 22, 24, 12, 24);
        p.cubicTo(23, 24, 30, 28, 30, 37); p.cubicTo(30, 50, 11, 53, 1, 43);
        break;
    case 4:
        p.moveTo(23, 48); p.lineTo(23, 0); p.lineTo(0, 33); p.lineTo(30, 33);
        break;
    case 5:
        p.moveTo(28, 0); p.lineTo(3, 0); p.lineTo(2, 23);
        p.cubicTo(16, 16, 30, 22, 30, 35); p.cubicTo(30, 49, 12, 54, 1, 43);
        break;
    case 6:
        p.moveTo(27, 3); p.cubicTo(8, -8, 0, 13, 0, 31);
        p.cubicTo(0, 54, 30, 54, 30, 34); p.cubicTo(30, 17, 8, 16, 1, 30);
        break;
    case 7:
        p.moveTo(0, 0); p.lineTo(30, 0); p.lineTo(10, 48);
        break;
    case 8:
        p.moveTo(15, 23); p.cubicTo(-4, 18, -3, 0, 15, 0);
        p.cubicTo(33, 0, 34, 18, 15, 23);
        p.cubicTo(-6, 29, -4, 48, 15, 48); p.cubicTo(34, 48, 36, 29, 15, 23);
        break;
    case 9:
        p.moveTo(3, 45); p.cubicTo(22, 56, 30, 35, 30, 17);
        p.cubicTo(30, -6, 0, -6, 0, 14); p.cubicTo(0, 31, 22, 32, 29, 18);
        break;
    }
    QPainterPathStroker stroker;
    stroker.setWidth(5.5);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(p);
}

QPainterPath gradeShape(int grade)
{
    QPainterPath shape;
    shape.setFillRule(Qt::WindingFill);
    if (grade == aiomon::core::WindIconUnknown) {
        shape.addRoundedRect(QRectF(-13, -2.5, 26, 5), 2.5, 2.5);
        return shape;
    }
    const QString text = QString::number(grade);
    qreal x = 0;
    for (const auto ch : text) {
        const auto glyph = digit(ch.digitValue());
        const auto box = glyph.boundingRect();
        shape.addPath(QTransform::fromTranslate(x - box.left(), -box.top()).map(glyph));
        x += box.width() + 6;
    }
    const auto bounds = shape.boundingRect();
    // Single digits are taller; pairs remain broad enough to fill the ring.
    const qreal height = text.size() == 1 ? 40 : 27;
    const qreal scale = qMin(height / bounds.height(), 51 / bounds.width());
    QTransform transform;
    transform.scale(scale, scale);
    transform.translate(-bounds.center().x(), -bounds.center().y());
    return transform.map(shape);
}

void drawCell(QPainter &painter, int row, int column)
{
    painter.save();
    painter.translate((column + 0.5) * aiomon::core::WindIconCellSize,
                      (row + 0.5) * aiomon::core::WindIconCellSize);
    const QColor ring("#AAB8C6");
    const QColor ink("#E8EDF2");
    QPen pen(ring, 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (row == 17) pen.setStyle(Qt::DashLine); // Variable direction, not calm.
    else if (row == aiomon::core::WindIconUnknown) pen.setColor(QColor("#8592A0"));
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QPointF(0, 0), 30, 30);
    if (row < 16) {
        painter.save();
        painter.rotate(row * 22.5); // Meteorological source direction: N is up.
        QPainterPath arrow;
        arrow.moveTo(0, -47); arrow.lineTo(17, -25);
        arrow.quadTo(0, -31.875, -17, -25); arrow.closeSubpath();
        painter.fillPath(arrow, ring);
        painter.restore();
    }
    painter.fillPath(gradeShape(column), ink);
    painter.restore();
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() > 2) {
        QTextStream(stderr) << "Usage: aiomon-generate-wind-atlas [output.png]\n";
        return 1;
    }
    const QString output = app.arguments().value(1, QStringLiteral("assets/weather/wind-atlas.png"));
    constexpr int supersample = 4;
    const QSize size(aiomon::core::WindIconCellSize * aiomon::core::WindIconColumns,
                     aiomon::core::WindIconCellSize * aiomon::core::WindIconRows);
    QImage image(size * supersample, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(supersample, supersample);
    for (int row = 0; row < aiomon::core::WindIconRows; ++row)
        for (int column = 0; column < aiomon::core::WindIconColumns; ++column)
            drawCell(painter, row, column);
    painter.end();
    if (!QDir().mkpath(QFileInfo(output).absolutePath())
        || !image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(output, "PNG")) {
        QTextStream(stderr) << "Cannot save atlas: " << output << '\n';
        return 1;
    }
    QTextStream(stdout) << output << " (" << size.width() << 'x' << size.height()
                        << ", 19x19 cells, transparent PNG)\n";
    return 0;
}
