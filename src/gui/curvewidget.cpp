#include "gui/curvewidget.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kMinTemp = 30.0;
constexpr double kMaxTemp = 100.0;
constexpr int kMinRpm = 0;
constexpr int kMaxRpm = 4500;
} // namespace

CurveWidget::CurveWidget(QWidget *parent)
    : QWidget(parent)
{
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(320, 180);
}

QSize CurveWidget::sizeHint() const
{
    return {520, 220};
}

QSize CurveWidget::minimumSizeHint() const
{
    return {320, 180};
}

void CurveWidget::setCurve(const bs2pro::Curve &curve)
{
    curve_ = curve;
    update();
}

QRectF CurveWidget::plotRect() const
{
    return rect().adjusted(44, 12, -12, -28);
}

QPointF CurveWidget::mapPoint(double temp, int rpm) const
{
    const QRectF area = plotRect();
    const double tx = (temp - kMinTemp) / (kMaxTemp - kMinTemp);
    const double ry = static_cast<double>(rpm - kMinRpm) / (kMaxRpm - kMinRpm);
    return {
        area.left() + static_cast<qreal>(tx * area.width()),
        area.bottom() - static_cast<qreal>(ry * area.height()),
    };
}

void CurveWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF area = plotRect();

    // 背景网格。
    painter.fillRect(area, QColor(13, 15, 19));
    painter.setPen(QPen(QColor(38, 44, 55), 1));
    for (int temp = static_cast<int>(kMinTemp); temp <= static_cast<int>(kMaxTemp); temp += 10) {
        const QPointF p = mapPoint(temp, kMinRpm);
        painter.drawLine(QPointF(p.x(), area.top()), QPointF(p.x(), area.bottom()));
    }
    for (int rpm = 0; rpm <= kMaxRpm; rpm += 1000) {
        const QPointF p = mapPoint(kMinTemp, rpm);
        painter.drawLine(QPointF(area.left(), p.y()), QPointF(area.right(), p.y()));
    }

    // 坐标标签。
    painter.setPen(QColor(139, 149, 165));
    QFont label = painter.font();
    label.setPointSizeF(8);
    painter.setFont(label);
    for (int temp = static_cast<int>(kMinTemp); temp <= static_cast<int>(kMaxTemp); temp += 20) {
        const QPointF p = mapPoint(temp, kMinRpm);
        painter.drawText(QPointF(p.x() - 10, area.bottom() + 15), QString::number(temp) + "℃");
    }
    for (int rpm = 0; rpm <= kMaxRpm; rpm += 1500) {
        const QPointF p = mapPoint(kMinTemp, rpm);
        painter.drawText(QPointF(2, p.y() + 4), QString::number(rpm));
    }

    if (curve_.size() < 2) {
        return;
    }

    // 曲线填充。
    QPainterPath fill;
    fill.moveTo(mapPoint(curve_.front().tempC, kMinRpm));
    for (const auto &point : curve_) {
        fill.lineTo(mapPoint(point.tempC, point.rpm));
    }
    fill.lineTo(mapPoint(curve_.back().tempC, kMinRpm));
    fill.closeSubpath();
    painter.fillPath(fill, QColor(45, 212, 191, 28));

    // 曲线本体。
    QPainterPath line;
    line.moveTo(mapPoint(curve_.front().tempC, curve_.front().rpm));
    for (std::size_t i = 1; i < curve_.size(); ++i) {
        line.lineTo(mapPoint(curve_[i].tempC, curve_[i].rpm));
    }
    painter.setPen(QPen(QColor(45, 212, 191), 2));
    painter.drawPath(line);

    // 控制点。
    for (std::size_t i = 0; i < curve_.size(); ++i) {
        const QPointF p = mapPoint(curve_[i].tempC, curve_[i].rpm);
        const bool active = static_cast<int>(i) == dragIndex_;
        painter.setBrush(active ? QColor(56, 189, 248) : QColor(45, 212, 191));
        painter.setPen(QPen(QColor(13, 15, 19), 2));
        painter.drawEllipse(p, active ? 7 : 5, active ? 7 : 5);
    }
}

void CurveWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QPointF pos = event->position();
    int best = -1;
    double bestDistance = 24.0;
    for (std::size_t i = 0; i < curve_.size(); ++i) {
        const QPointF p = mapPoint(curve_[i].tempC, curve_[i].rpm);
        const double distance = std::hypot(p.x() - pos.x(), p.y() - pos.y());
        if (distance < bestDistance) {
            bestDistance = distance;
            best = static_cast<int>(i);
        }
    }
    if (best >= 0) {
        dragIndex_ = best;
        update();
    }
}

void CurveWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (dragIndex_ < 0) {
        return;
    }
    applyDrag(event->position());
}

void CurveWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || dragIndex_ < 0) {
        return;
    }
    dragIndex_ = -1;
    update();
    emit curveChanged(curve_);
}

void CurveWidget::applyDrag(const QPointF &pos)
{
    const QRectF area = plotRect();
    const double ratio = (area.bottom() - pos.y()) / area.height();
    const double clamped = std::clamp(ratio, 0.0, 1.0);
    const int rpm = kMinRpm + static_cast<int>(std::lround(clamped * (kMaxRpm - kMinRpm)));

    // 转速取整到 50，避免抖动。
    curve_[static_cast<std::size_t>(dragIndex_)].rpm = (rpm / 50) * 50;
    update();
}
