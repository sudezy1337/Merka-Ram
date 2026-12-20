#pragma once
#include <QWidget>
#include <QElapsedTimer>
#include <deque>
class History final : public QWidget {
public:
    explicit History(QWidget *parent = nullptr);
    void record(int percent, int intervalSeconds);
    void setPeriod(int minutes);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    struct Point { qint64 time; int percent; bool gap; };
    QElapsedTimer clock;
    std::deque<Point> points;
    int period = 5;
};
