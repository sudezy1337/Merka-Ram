#include "Memory.h"
#include <windows.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>

namespace {
class FreePagesCounter {
public:
    ~FreePagesCounter() { if (query) PdhCloseQuery(query); }
    PDH_STATUS read(quint64 &bytes) {
        PDH_STATUS status = ERROR_SUCCESS;
        if (!query) status = PdhOpenQueryW(nullptr, 0, &query);
        if (!status && !counter)
            status = PdhAddEnglishCounterW(query, LR"(\Memory\Free & Zero Page List Bytes)", 0, &counter);
        if (!status) status = PdhCollectQueryData(query);
        PDH_FMT_COUNTERVALUE value{};
        if (!status) status = PdhGetFormattedCounterValue(counter, PDH_FMT_LARGE, nullptr, &value);
        if (!status && value.CStatus != PDH_CSTATUS_VALID_DATA && value.CStatus != PDH_CSTATUS_NEW_DATA)
            status = value.CStatus;
        if (!status) bytes = quint64(value.largeValue);
        return status;
    }
private:
    PDH_HQUERY query{};
    PDH_HCOUNTER counter{};
};
}

QString windowsError(DWORD code) {
    wchar_t buffer[1024]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, code, 0, buffer, 1024, nullptr);
    return QString("Win32 %1 · %2").arg(code).arg(QString::fromWCharArray(buffer).trimmed());
}

Snapshot measure() {
    Snapshot s;
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    if (GlobalMemoryStatusEx(&m))
        s.ram = Physical{m.ullTotalPhys, m.ullAvailPhys, int(m.dwMemoryLoad)};
    else
        s.errors << "GlobalMemoryStatusEx · " + windowsError(GetLastError());

    PERFORMANCE_INFORMATION p{};
    if (GetPerformanceInfo(&p, sizeof(p)))
        s.counters = Counters{quint64(p.CommitTotal) * p.PageSize,
                              quint64(p.CommitLimit) * p.PageSize, p.ProcessCount};
    else
        s.errors << "GetPerformanceInfo · " + windowsError(GetLastError());

    PROCESS_MEMORY_COUNTERS pm{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof(pm)))
        s.workingSet = pm.WorkingSetSize;
    else
        s.errors << "GetProcessMemoryInfo · " + windowsError(GetLastError());
    thread_local FreePagesCounter freePages;
    quint64 bytes = 0;
    auto status = freePages.read(bytes);
    if (!status) s.freePagesBytes = bytes;
    else s.errors << QString("Free & Zero Page List Bytes · PDH 0x%1").arg(quint32(status),8,16,QChar('0'));
    return s;
}

TrimResult trimSelf() {
    TrimResult r;
    r.before = measure();
    if (!EmptyWorkingSet(GetCurrentProcess()))
        r.error = windowsError(GetLastError());
    r.after = measure();
    return r;
}
