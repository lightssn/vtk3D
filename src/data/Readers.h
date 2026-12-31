#pragma once
#include "ProjectData.h"
#include "foundation/Task.h"
#include <QStringList>
#include <QList>
struct DicomSeriesInfo {
    QString uid;
    QString description;
    int imageCount = 0;
    bool isVolume = false;
};
class VolumeReader {
  public:
    VolumeData read(const QString &, const Task & = {}) const;
};
class DicomReader {
  public:
    QStringList series(const QString &directory) const;
    QList<DicomSeriesInfo> seriesInfo(const QString &directory, const Task &task) const;
    VolumeData read(const QString &directory, const QString &seriesUid = {}, const Task & = {}) const;
};
