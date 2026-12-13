#include "cal_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QJsonArray complexVecToJson(const QVector<std::complex<double>> &vec) {
    QJsonArray arr;
    for (const auto &c : vec) {
        arr.append(c.real());
        arr.append(c.imag());
    }
    return arr;
}

bool jsonToComplexVec(const QJsonArray &arr, int expectedCount, QVector<std::complex<double>> &out) {
    if (arr.size() != expectedCount * 2) return false;
    out.resize(expectedCount);
    for (int i = 0; i < expectedCount; ++i) {
        out[i] = { arr[2 * i].toDouble(), arr[2 * i + 1].toDouble() };
    }
    return true;
}

} // namespace

CalStore::CalStore(const QString &filePath) {
    if (!filePath.isEmpty()) {
        m_filePath = filePath;
    } else {
        const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        m_filePath = baseDir + QStringLiteral("/calibrations.json");
    }
    load();
}

const QVector<CalRangeDef> &CalStore::ranges() {
    static const QVector<CalRangeDef> kRanges = {
        { 0, QStringLiteral("HF (1.5 \u2013 32 MHz)"),            1'500'000ULL,    32'000'000ULL },
        { 1, QStringLiteral("VHF / UHF (45 \u2013 500 MHz)"),    45'000'000ULL,   500'000'000ULL },
        { 2, QStringLiteral("LoRa / 33cm (800 \u2013 1350 MHz)"),800'000'000ULL, 1'350'000'000ULL },
        { 3, QStringLiteral("SHF Low (1.3 \u2013 3.0 GHz)"),  1'300'000'000ULL, 3'000'000'000ULL },
        { 4, QStringLiteral("SHF High (3.0 \u2013 6.3 GHz)"), 3'000'000'000ULL, 6'300'000'000ULL },
    };
    return kRanges;
}

bool CalStore::load() {
    m_cals.clear();
    QFile file(m_filePath);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) return false;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    const QJsonArray arr = doc.object().value(QStringLiteral("calibrations")).toArray();
    for (const QJsonValue &val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        rf::SolCalibration cal;
        cal.rangeIndex = obj.value(QStringLiteral("rangeIndex")).toInt(-1);
        cal.name = obj.value(QStringLiteral("name")).toString();
        cal.startHz = static_cast<uint64_t>(obj.value(QStringLiteral("startHz")).toInteger(0));
        cal.stopHz = static_cast<uint64_t>(obj.value(QStringLiteral("stopHz")).toInteger(0));
        cal.timestamp = obj.value(QStringLiteral("timestamp")).toString();

        const QJsonArray freqsArr = obj.value(QStringLiteral("freqsHz")).toArray();
        const int n = static_cast<int>(freqsArr.size());
        if (n < 2) continue;
        cal.freqsHz.resize(n);
        for (int i = 0; i < n; ++i) {
            cal.freqsHz[i] = static_cast<uint64_t>(freqsArr[i].toInteger(0));
        }

        if (!jsonToComplexVec(obj.value(QStringLiteral("e00")).toArray(), n, cal.e00)) continue;
        if (!jsonToComplexVec(obj.value(QStringLiteral("e11")).toArray(), n, cal.e11)) continue;
        if (!jsonToComplexVec(obj.value(QStringLiteral("deltaE")).toArray(), n, cal.deltaE)) continue;

        if (cal.isValid()) {
            m_cals.push_back(std::move(cal));
        }
    }
    return true;
}

bool CalStore::save() const {
    const QFileInfo fi(m_filePath);
    if (!fi.absolutePath().isEmpty()) {
        QDir().mkpath(fi.absolutePath());
    }

    QJsonArray arr;
    for (const auto &cal : m_cals) {
        if (!cal.isValid()) continue;
        QJsonObject obj;
        obj.insert(QStringLiteral("rangeIndex"), cal.rangeIndex);
        obj.insert(QStringLiteral("name"), cal.name);
        obj.insert(QStringLiteral("startHz"), static_cast<qint64>(cal.startHz));
        obj.insert(QStringLiteral("stopHz"), static_cast<qint64>(cal.stopHz));
        obj.insert(QStringLiteral("timestamp"), cal.timestamp);

        QJsonArray freqsArr;
        for (uint64_t f : cal.freqsHz) {
            freqsArr.append(static_cast<qint64>(f));
        }
        obj.insert(QStringLiteral("freqsHz"), freqsArr);
        obj.insert(QStringLiteral("e00"), complexVecToJson(cal.e00));
        obj.insert(QStringLiteral("e11"), complexVecToJson(cal.e11));
        obj.insert(QStringLiteral("deltaE"), complexVecToJson(cal.deltaE));
        arr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("calibrations"), arr);

    QSaveFile file(m_filePath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

std::optional<rf::SolCalibration> CalStore::findCovering(uint64_t loHz, uint64_t hiHz) const {
    int bestIdx = -1;
    uint64_t bestSpan = 0;
    for (int i = 0; i < m_cals.size(); ++i) {
        const auto &cal = m_cals[i];
        if (!cal.covers(loHz, hiHz)) continue;
        const uint64_t span = cal.stopHz - cal.startHz;
        if (bestIdx < 0 || span < bestSpan) {
            bestIdx = i;
            bestSpan = span;
        }
    }
    if (bestIdx < 0) return std::nullopt;
    return m_cals[bestIdx];
}

std::optional<rf::SolCalibration> CalStore::findByRange(int rangeIndex) const {
    for (const auto &cal : m_cals) {
        if (cal.rangeIndex == rangeIndex && cal.isValid()) {
            return cal;
        }
    }
    return std::nullopt;
}

bool CalStore::upsert(const rf::SolCalibration &cal) {
    if (!cal.isValid()) return false;
    bool replaced = false;
    for (auto &existing : m_cals) {
        if (existing.rangeIndex == cal.rangeIndex) {
            existing = cal;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_cals.push_back(cal);
    }
    return save();
}

bool CalStore::removeRange(int rangeIndex) {
    const auto oldSize = m_cals.size();
    m_cals.erase(std::remove_if(m_cals.begin(), m_cals.end(),
                                [rangeIndex](const rf::SolCalibration &c) {
                                    return c.rangeIndex == rangeIndex;
                                }),
                 m_cals.end());
    if (m_cals.size() == oldSize) return true;
    return save();
}
