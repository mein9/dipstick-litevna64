#pragma once

#include "rf_analyzer.h"

#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

struct CalRangeDef {
    int index = 0;
    QString name;
    uint64_t startHz = 0;
    uint64_t stopHz = 0;
};

class CalStore {
public:
    explicit CalStore(const QString &filePath = {});

    static const QVector<CalRangeDef> &ranges();

    QString filePath() const { return m_filePath; }

    bool load();
    bool save() const;

    const QVector<rf::SolCalibration> &calibrations() const { return m_cals; }
    std::optional<rf::SolCalibration> findCovering(uint64_t loHz, uint64_t hiHz) const;
    std::optional<rf::SolCalibration> findByRange(int rangeIndex) const;

    bool upsert(const rf::SolCalibration &cal);
    bool removeRange(int rangeIndex);

private:
    QString m_filePath;
    QVector<rf::SolCalibration> m_cals;
};
