// A folder with sample kernel files.
#pragma once
#include "core/collector.h"
#include "core/sampler.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>

struct Fixture {
    QTemporaryDir folder;
    argussweep::SystemPaths paths;

    Fixture()
    {
        const std::string root = folder.path().toStdString();
        paths = {root + "/proc", root + "/sys", root + "/pci.ids", root + "/amdgpu.ids", root + "/udev"};
    }
    // Makes a file of the pretended system, and the folders above it.
    void write(const char *path, const QByteArray &text) const
    {
        const QString full = folder.filePath(QString::fromUtf8(path));
        QDir().mkpath(QFileInfo(full).path());
        QFile file(full);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }
    // Makes a link inside the pretended system.
    void link(const char *from, const char *to) const
    {
        const QString full = folder.filePath(QString::fromUtf8(from));
        QDir().mkpath(QFileInfo(full).path());
        QVERIFY(QFile::link(folder.filePath(QString::fromUtf8(to)), full));
    }
};

// One reading of a device; nullptr when it was not reported.
inline const argussweep::Reading *find(const std::vector<argussweep::Device> &devices, std::string_view id, argussweep::MetricId metric)
{
    for (const auto &device : devices)
        if (device.id == id)
            for (const auto &reading : device.readings)
                if (reading.metric == metric)
                    return &reading;
    return nullptr;
}

// The text of a reading, or "(no text)", which no reading has.
inline std::string text(const argussweep::Reading *reading)
{
    const std::string *value = reading != nullptr ? std::get_if<std::string>(&reading->value) : nullptr;
    return value != nullptr ? *value : std::string("(no text)");
}

// The number of a reading, or -1 when it has none.
inline double number(const argussweep::Reading *reading)
{
    return reading != nullptr && reading->status == argussweep::Status::Ok ? std::get<double>(reading->value) : -1;
}
