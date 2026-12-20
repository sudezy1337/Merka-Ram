#include "History.h"
#include <QPainter>
#include <QPainterPath>
#include <QTime>

History::History(QWidget *parent) : QWidget(parent) {
    clock.start();
    setMinimumHeight(124);
}
void History::setPeriod(int minutes) { period = minutes; update(); }
void History::record(int percent, int intervalSeconds) {
    const auto now = clock.elapsed();
    while (!points.empty() && points.front().time < now - 3600000) points.pop_front();
    bool gap = points.empty() || now - points.back().time > intervalSeconds * 2500;
    points.push_back({now, percent, gap});
    update();
}
void History::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    int line = fontMetrics().height();
    QRectF plot(2,line/2,width()-fontMetrics().horizontalAdvance("100%")-14,height()-2*line);
    if (plot.width() < 1 || plot.height() < 1) return;
    QColor ink = palette().color(QPalette::WindowText);
    QColor grid = ink; grid.setAlpha(45);
    for (int value : {0,50,100}) {
        auto y = plot.bottom() - plot.height()*value/100;
        p.setPen(grid); p.drawLine(QPointF(plot.left(),y), QPointF(plot.right(),y));
        p.setPen(ink); p.drawText(QPointF(plot.right()+5,y+line/3),QString::number(value)+"%");
    }
    const auto end = clock.elapsed(), start = end - period*60000;
    auto time = QTime::currentTime();
    p.drawText(QPointF(2,height()-2),time.addSecs(-period*60).toString("HH:mm:ss"));
    QString last = time.toString("HH:mm:ss");
    p.drawText(QPointF(plot.right()-fontMetrics().horizontalAdvance(last),height()-2),last);
    QPainterPath path, fill;
    QPointF previous;
    bool gap = true;
    QColor curve = palette().color(QPalette::Highlight);
    for (auto v : points) {
        if (v.time < start || v.percent < 0) { gap = true; continue; }
        QPointF pt(plot.left()+plot.width()*(v.time-start)/(end-start),
                   plot.bottom()-plot.height()*v.percent/100);
        if (gap || v.gap) {
            path.moveTo(pt);
            p.setPen(Qt::NoPen); p.setBrush(curve); p.drawEllipse(pt,2,2);
        } else {
            path.lineTo(pt);
            fill.moveTo(previous.x(),plot.bottom());
            fill.lineTo(previous);
            fill.lineTo(pt);
            fill.lineTo(pt.x(),plot.bottom());
            fill.closeSubpath();
        }
        previous = pt;
        gap = false;
    }
    auto tint = curve;
    tint.setAlpha(63);
    auto fade = curve;
    fade.setAlpha(6);
    QLinearGradient gradient(plot.topLeft(),plot.bottomLeft());
    gradient.setColorAt(0,tint);
    gradient.setColorAt(1,fade);
    p.fillPath(fill,gradient);
    p.setPen(QPen(curve,2.6)); p.setBrush(Qt::NoBrush); p.drawPath(path);
}
