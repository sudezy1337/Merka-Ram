#pragma once
#include <QStringList>
#include <optional>

struct Physical {
    quint64 total, available;
    int load;
};
struct Counters {
    quint64 committed, limit;
    unsigned long processes;
};
struct Snapshot {
    std::optional<Physical> ram;
    std::optional<Counters> counters;
    std::optional<quint64> workingSet;
    std::optional<quint64> freePagesBytes;
    QStringList errors;
};
struct TrimResult {
    Snapshot before, after;
    QString error;
};
Snapshot measure();
TrimResult trimSelf();
QString windowsError(unsigned long code);

