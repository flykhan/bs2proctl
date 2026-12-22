// 风扇曲线编辑控件：温度 30..100℃，转速 0..4500 RPM。
#pragma once

#include <QPointF>
#include <QRectF>
#include <QVector>
#include <QWidget>

#include "core/curve.h"

class QMouseEvent;
class QPaintEvent;

class CurveWidget : public QWidget {
    Q_OBJECT

public:
    explicit CurveWidget(QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    void setCurve(const bs2pro::Curve &curve);
    bs2pro::Curve curve() const { return curve_; }

signals:
    void curveChanged(const bs2pro::Curve &curve);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QRectF plotRect() const;
    QPointF mapPoint(double temp, int rpm) const;
    void applyDrag(const QPointF &pos);

    bs2pro::Curve curve_;
    int dragIndex_ = -1;
};
