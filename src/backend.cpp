#include "backend.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr double kTuneStepsKHz[] = { 1.0, 5.0, 10.0, 25.0, 50.0, 100.0, 250.0, 1000.0 };
constexpr int kTuneStepCount = static_cast<int>(sizeof(kTuneStepsKHz) / sizeof(kTuneStepsKHz[0]));

constexpr int kDefaultSweepPoints = 101;
constexpr int kMultiBandPoints = 61;
constexpr int kCableSweepPoints = 201;
constexpr int kCoaxTestPoints = 151;
constexpr int kCalSweepPoints = 201;

constexpr uint64_t kCableStartHz = 2'000'000ULL;
constexpr uint64_t kCableStopHz = 160'000'000ULL;
constexpr uint64_t kCoaxTestStartHz = 3'000'000ULL;
constexpr uint64_t kCoaxTestStopHz = 60'000'000ULL;

double safeDouble(double v, double fallback) {
    return std::isfinite(v) ? v : fallback;
}

} // namespace

Backend::Backend(const QString &calStorePath, bool forceSimulate, QObject *parent)
    : QObject(parent)
    , m_cancel(std::make_shared<std::atomic<bool>>(false))
    , m_vna(std::make_unique<VnaProtocol>(m_cancel))
    , m_calStore(calStorePath) {
    m_worker = new QObject();
    m_worker->moveToThread(&m_workerThread);
    m_workerThread.setObjectName(QStringLiteral("DipstickVnaWorker"));
    m_workerThread.start();

    m_targetFreqHz = rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion);
    m_tuneFreqHz = m_targetFreqHz;

    rebuildBandNames();
    rebuildCoaxPresets();
    rebuildCalRanges();
    updateCalStatusForCurrentBand();

    m_tuneTimer.setSingleShot(true);
    m_tuneTimer.setInterval(80);
    connect(&m_tuneTimer, &QTimer::timeout, this, &Backend::scheduleNextTuneSample);

    const bool envSim = qEnvironmentVariable("DIPSTICK_SIMULATE") == QStringLiteral("1");
    const bool lookShot = !qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT").isEmpty();

    if (forceSimulate || envSim || lookShot) {
        m_simulating = true;
        m_connected = true;
        m_deviceLabel = QStringLiteral("Simulator");
        m_batteryMv = 4080;
        m_batteryPct = VnaProtocol::batteryPercentFromMv(m_batteryMv);
        QTimer::singleShot(0, this, &Backend::triggerSweep);
    } else {
        QTimer::singleShot(0, this, &Backend::connectHardware);
    }
}

Backend::~Backend() {
    m_shuttingDown = true;
    m_tuneTimer.stop();
    m_tuneRunning = false;
    m_cancel->store(true, std::memory_order_relaxed);

    if (m_workerThread.isRunning() && m_worker) {
        QMetaObject::invokeMethod(
            m_worker,
            [this]() {
                if (m_vna) {
                    m_vna->disconnectDevice();
                }
            },
            Qt::BlockingQueuedConnection);
        m_worker->deleteLater();
        m_worker = nullptr;
        m_workerThread.quit();
        m_workerThread.wait();
    }
}

QString Backend::currentBandName() const {
    const auto &bands = rf::bandPresets();
    if (m_bandIndex < 0 || m_bandIndex >= bands.size()) return {};
    return bands[m_bandIndex].name;
}

QString Backend::currentBandRangeText() const {
    const uint64_t lo = rf::bandLoHz(m_bandIndex, m_ituRegion);
    const uint64_t hi = rf::bandHiHz(m_bandIndex, m_ituRegion);
    return QStringLiteral("%1 \u2013 %2").arg(rf::formatFrequency(lo), rf::formatFrequency(hi));
}

QString Backend::currentSubModeName() const {
    return rf::subModeName(m_subMode);
}

double Backend::bandLoMHz() const {
    return static_cast<double>(rf::bandLoHz(m_bandIndex, m_ituRegion)) / 1e6;
}

double Backend::bandHiMHz() const {
    return static_cast<double>(rf::bandHiHz(m_bandIndex, m_ituRegion)) / 1e6;
}

void Backend::rebuildBandNames() {
    QVariantList list;
    const auto &bands = rf::bandPresets();
    list.reserve(bands.size());
    for (const auto &b : bands) {
        QVariantMap item;
        item.insert(QStringLiteral("index"), b.index);
        item.insert(QStringLiteral("name"), b.name);
        item.insert(QStringLiteral("group"), b.group);
        item.insert(QStringLiteral("loMHz"), static_cast<double>(rf::bandLoHz(b.index, m_ituRegion)) / 1e6);
        item.insert(QStringLiteral("hiMHz"), static_cast<double>(rf::bandHiHz(b.index, m_ituRegion)) / 1e6);
        list.push_back(item);
    }
    m_bandNames = std::move(list);
    emit bandNamesChanged();
}

void Backend::rebuildCoaxPresets() {
    QVariantList list;
    for (const auto &c : rf::coaxPresets()) {
        QVariantMap item;
        item.insert(QStringLiteral("index"), c.index);
        item.insert(QStringLiteral("name"), c.name);
        item.insert(QStringLiteral("vf"), c.vf);
        item.insert(QStringLiteral("isCustom"), c.isCustom);
        list.push_back(item);
    }
    m_coaxPresets = std::move(list);
    emit coaxPresetsChanged();
}

void Backend::rebuildCalRanges() {
    QVariantList list;
    for (const auto &r : CalStore::ranges()) {
        const auto existing = m_calStore.findByRange(r.index);
        QVariantMap item;
        item.insert(QStringLiteral("index"), r.index);
        item.insert(QStringLiteral("name"), r.name);
        item.insert(QStringLiteral("startMHz"), static_cast<double>(r.startHz) / 1e6);
        item.insert(QStringLiteral("stopMHz"), static_cast<double>(r.stopHz) / 1e6);
        item.insert(QStringLiteral("calibrated"), existing.has_value());
        item.insert(QStringLiteral("timestamp"), existing ? existing->timestamp : QString());
        list.push_back(item);
    }
    m_calRanges = std::move(list);
}

void Backend::updateCalStatusForCurrentBand() {
    const auto range = rf::sweepRangeForBand(m_bandIndex, m_ituRegion);
    const uint64_t lo = rf::bandLoHz(m_bandIndex, m_ituRegion);
    const uint64_t hi = rf::bandHiHz(m_bandIndex, m_ituRegion);

    auto cal = m_calStore.findCovering(range.startHz, range.stopHz);
    if (!cal) {
        cal = m_calStore.findCovering(lo, hi);
    }
    m_hasCalForCurrentBand = cal.has_value();
    m_calStatusText = cal ? QStringLiteral("CAL OK") : QStringLiteral("NO CAL");
    emit calChanged();
}

void Backend::setSweeping(bool active) {
    if (m_sweeping == active) return;
    m_sweeping = active;
    emit sweepingChanged();
}

void Backend::setStatusError(const QString &err) {
    if (m_statusError == err) return;
    m_statusError = err;
    emit statusErrorChanged();
}

double Backend::activeVf() const {
    const auto &presets = rf::coaxPresets();
    if (m_coaxPresetIndex >= 0 && m_coaxPresetIndex < presets.size()) {
        if (!presets[m_coaxPresetIndex].isCustom) {
            return presets[m_coaxPresetIndex].vf;
        }
    }
    return m_customVf;
}

QVector<std::complex<double>> Backend::applyCalibrationIfAvailable(
    const QVector<uint64_t> &freqsHz,
    const QVector<std::complex<double>> &rawGammas,
    bool *appliedOut) const {
    if (appliedOut) *appliedOut = false;
    if (freqsHz.isEmpty() || rawGammas.size() != freqsHz.size()) return rawGammas;

    const auto cal = m_calStore.findCovering(freqsHz.first(), freqsHz.last());
    if (!cal) return rawGammas;

    QVector<std::complex<double>> out(rawGammas.size());
    for (int i = 0; i < rawGammas.size(); ++i) {
        out[i] = cal->apply(freqsHz[i], rawGammas[i]);
    }
    if (appliedOut) *appliedOut = true;
    return out;
}

void Backend::setMode(int mode) {
    const int clamped = std::clamp(mode, 0, 5);
    if (m_mode == clamped) return;
    if (m_mode == 1 && clamped != 1) {
        stopTune();
    }
    m_mode = clamped;
    if (m_mode == 1 && m_tuneFreqHz == 0) {
        m_tuneFreqHz = m_targetFreqHz;
        emit tuneChanged();
    }
    emit modeChanged();
}

void Backend::connectHardware() {
    stopTune();
    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setStatusError({});
    setSweeping(true);

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen]() {
            QString err;
            const bool ok = m_vna->connectDevice({}, &err);
            const VnaDeviceInfo info = m_vna->deviceInfo();

            QMetaObject::invokeMethod(
                this,
                [this, gen, ok, info, err]() {
                    if (m_shuttingDown || gen != m_requestGen) return;
                    setSweeping(false);
                    if (ok) {
                        m_simulating = false;
                        m_connected = true;
                        m_deviceLabel = info.label();
                        m_portPath = info.portPath;
                        m_batteryMv = info.batteryMv;
                        m_batteryPct = info.batteryPct;
                        setStatusError({});
                        emit connectionChanged();
                        emit batteryChanged();
                        triggerSweep();
                    } else {
                        m_simulating = false;
                        m_connected = false;
                        m_deviceLabel = QStringLiteral("No VNA detected");
                        m_portPath.clear();
                        m_batteryMv = 0;
                        m_batteryPct = 0;
                        setStatusError(err);
                        emit connectionChanged();
                        emit batteryChanged();
                    }
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

void Backend::toggleSimulator() {
    stopTune();
    ++m_requestGen;
    if (m_simulating) {
        m_simulating = false;
        m_connected = false;
        m_deviceLabel = QStringLiteral("No VNA detected");
        m_portPath.clear();
        m_batteryMv = 0;
        m_batteryPct = 0;
        setStatusError({});
        emit connectionChanged();
        emit batteryChanged();
        return;
    }

    // Disconnect hardware cleanly before entering simulator mode
    m_cancel->store(true, std::memory_order_relaxed);
    QMetaObject::invokeMethod(
        m_worker,
        [this]() {
            m_vna->disconnectDevice();
        },
        Qt::QueuedConnection);

    m_simulating = true;
    m_connected = true;
    m_deviceLabel = QStringLiteral("Simulator");
    m_portPath.clear();
    m_batteryMv = 4080;
    m_batteryPct = VnaProtocol::batteryPercentFromMv(m_batteryMv);
    setStatusError({});
    emit connectionChanged();
    emit batteryChanged();
    triggerSweep();
}

void Backend::disconnectHardware() {
    stopTune();
    ++m_requestGen;
    m_cancel->store(true, std::memory_order_relaxed);
    setSweeping(false);

    QMetaObject::invokeMethod(
        m_worker,
        [this]() {
            m_vna->disconnectDevice();
        },
        Qt::QueuedConnection);

    m_simulating = false;
    m_connected = false;
    m_deviceLabel = QStringLiteral("Disconnected");
    m_portPath.clear();
    m_batteryMv = 0;
    m_batteryPct = 0;
    setStatusError({});
    emit connectionChanged();
    emit batteryChanged();
}

void Backend::triggerSweep() {
    if (!m_connected) return;
    stopTune();

    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setSweeping(true);
    setStatusError({});

    const auto range = rf::sweepRangeForBand(m_bandIndex, m_ituRegion);
    const bool sim = m_simulating;
    const uint32_t seed = ++m_simTick;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, range, sim, seed]() {
            VnaSweepData data;
            QString err;
            bool ok = false;
            int mv = 0;
            int pct = 0;
            bool gotBat = false;

            if (sim) {
                data = VnaProtocol::simulateSweep(range.startHz, range.stopHz, kDefaultSweepPoints, SimTarget::Antenna, seed);
                ok = true;
            } else {
                ok = m_vna->sweepHardware(range.startHz, range.stopHz, kDefaultSweepPoints, 2, data, &err);
                if (ok) {
                    gotBat = m_vna->refreshBattery(mv, pct);
                }
            }

            QMetaObject::invokeMethod(
                this,
                [this, gen, ok, data, err, gotBat, mv, pct]() {
                    if (m_shuttingDown || gen != m_requestGen) return;
                    setSweeping(false);
                    if (gotBat) {
                        m_batteryMv = mv;
                        m_batteryPct = pct;
                        emit batteryChanged();
                    }
                    if (!ok) {
                        setStatusError(err.isEmpty() ? QStringLiteral("Sweep failed") : err);
                        return;
                    }
                    m_lastRawSweep = data;
                    processAntennaSweep(data);
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

void Backend::processAntennaSweep(const VnaSweepData &rawSweep) {
    if (rawSweep.freqsHz.size() < 2 || rawSweep.gammas.size() != rawSweep.freqsHz.size()) return;

    m_lastCalSweep.freqsHz = rawSweep.freqsHz;
    m_lastCalSweep.gammas = applyCalibrationIfAvailable(rawSweep.freqsHz, rawSweep.gammas);

    const auto analysis = rf::analyzeAntennaSweep(
        m_lastCalSweep.freqsHz, m_lastCalSweep.gammas, m_targetFreqHz, static_cast<double>(m_refImpedance));

    m_targetSwr = safeDouble(analysis.targetSwr, 99.9);
    m_targetSwrText = rf::formatSwr(analysis.targetSwr);
    m_verdict = analysis.verdict;
    m_stars = analysis.stars;
    m_bestSwr = safeDouble(analysis.bestSwr, 99.9);
    m_bestSwrText = rf::formatSwr(analysis.bestSwr);
    m_bestFreqMHz = static_cast<double>(analysis.bestFreqHz) / 1e6;
    m_bestFreqText = (analysis.flags & rf::FlagOpen)
                         ? QStringLiteral("--")
                         : rf::formatFrequency(analysis.bestFreqHz);

    if (analysis.flags & rf::FlagBwValid) {
        const bool edgeOverflow = (analysis.flags & (rf::FlagBwEdgeLo | rf::FlagBwEdgeHi)) != 0;
        m_bw2to1Text = rf::formatBandwidth(analysis.bwHz, edgeOverflow);
    } else {
        m_bw2to1Text = QStringLiteral("None");
    }

    m_impedanceText = rf::formatImpedance(analysis.targetR, analysis.targetX);
    m_returnLossText = QStringLiteral("%1 dB").arg(analysis.targetRlDb, 0, 'f', 1);
    m_trimHint = analysis.trimHint;
    m_trimDetail = analysis.trimDetail;

    // Build chart sweepPoints list
    QVariantList pts;
    const int n = static_cast<int>(m_lastCalSweep.freqsHz.size());
    pts.reserve(n);
    const double z0 = static_cast<double>(m_refImpedance);
    for (int i = 0; i < n; ++i) {
        const auto gRef = rf::reReferenceGamma(m_lastCalSweep.gammas[i], z0);
        const double s = rf::gammaToSwr(gRef);
        const auto z = rf::gammaToImpedance(gRef, z0);
        const double rl = rf::gammaToReturnLossDb(gRef);

        QVariantMap pt;
        pt.insert(QStringLiteral("freqMHz"), static_cast<double>(m_lastCalSweep.freqsHz[i]) / 1e6);
        pt.insert(QStringLiteral("swr"), std::isfinite(s) ? std::min(s, 99.9) : 99.9);
        pt.insert(QStringLiteral("re"), safeDouble(gRef.real(), 0.0));
        pt.insert(QStringLiteral("im"), safeDouble(gRef.imag(), 0.0));
        pt.insert(QStringLiteral("r"), std::clamp(safeDouble(z.real(), 0.0), -1e6, 1e6));
        pt.insert(QStringLiteral("x"), std::clamp(safeDouble(z.imag(), 0.0), -1e6, 1e6));
        pt.insert(QStringLiteral("rlDb"), safeDouble(rl, 0.0));
        pts.push_back(pt);
    }
    m_sweepPoints = std::move(pts);

    // Place marker on best dip by default
    m_markerIndex = std::clamp(analysis.bestIndex, 0, std::max(0, n - 1));

    emit analysisChanged();
    emit sweepPointsChanged();
    updateMarkerDisplay();
}

void Backend::updateMarkerDisplay() {
    const int n = static_cast<int>(m_lastCalSweep.freqsHz.size());
    if (n == 0 || m_markerIndex < 0 || m_markerIndex >= n) {
        m_markerFreqText = QStringLiteral("--");
        m_markerSwrText = QStringLiteral("--");
        m_markerImpedanceText = QStringLiteral("--");
        m_markerRlText = QStringLiteral("--");
        emit markerChanged();
        return;
    }

    const double z0 = static_cast<double>(m_refImpedance);
    const auto gRef = rf::reReferenceGamma(m_lastCalSweep.gammas[m_markerIndex], z0);
    const double s = rf::gammaToSwr(gRef);
    const auto z = rf::gammaToImpedance(gRef, z0);
    const double rl = rf::gammaToReturnLossDb(gRef);

    m_markerFreqText = rf::formatFrequency(m_lastCalSweep.freqsHz[m_markerIndex]);
    m_markerSwrText = rf::formatSwr(s);
    m_markerImpedanceText = rf::formatImpedance(z.real(), z.imag());
    m_markerRlText = QStringLiteral("%1 dB").arg(rl, 0, 'f', 1);
    emit markerChanged();
}

void Backend::selectBand(int index) {
    const int count = rf::bandCount();
    if (count <= 0) return;
    const int clamped = ((index % count) + count) % count;
    m_bandIndex = clamped;

    // Preserve subMode if valid on new band, else fall back to BAND
    if (rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion) == 0) {
        m_subMode = static_cast<int>(rf::SubMode::Band);
    }
    m_targetFreqHz = rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion);
    if (!m_tuneRunning) {
        m_tuneFreqHz = m_targetFreqHz;
        emit tuneChanged();
    }

    emit bandChanged();
    emit targetChanged();
    updateCalStatusForCurrentBand();
    if (m_connected) {
        triggerSweep();
    }
}

void Backend::nextBand() {
    selectBand(m_bandIndex + 1);
}

void Backend::prevBand() {
    selectBand(m_bandIndex - 1);
}

void Backend::cycleSubMode() {
    m_subMode = rf::nextValidSubMode(m_bandIndex, m_subMode, m_ituRegion, 1);
    m_targetFreqHz = rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion);
    if (!m_tuneRunning) {
        m_tuneFreqHz = m_targetFreqHz;
        emit tuneChanged();
    }
    emit bandChanged();
    emit targetChanged();
    if (!m_lastRawSweep.freqsHz.isEmpty()) {
        processAntennaSweep(m_lastRawSweep);
    }
}

void Backend::setItuRegion(int region) {
    if (region < 1 || region > 3) region = 2;
    if (m_ituRegion == region) return;
    m_ituRegion = region;
    rebuildBandNames();
    if (rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion) == 0) {
        m_subMode = static_cast<int>(rf::SubMode::Band);
    }
    m_targetFreqHz = rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion);
    emit settingsChanged();
    emit bandChanged();
    emit targetChanged();
    updateCalStatusForCurrentBand();
    if (m_connected) {
        triggerSweep();
    }
}

void Backend::setRefImpedance(int ohms) {
    const int normalized = (ohms == 75) ? 75 : 50;
    if (m_refImpedance == normalized) return;
    m_refImpedance = normalized;
    emit settingsChanged();
    if (!m_lastRawSweep.freqsHz.isEmpty()) {
        processAntennaSweep(m_lastRawSweep);
    }
}

void Backend::setTargetFreqMHz(double mhz) {
    if (!std::isfinite(mhz) || mhz <= 0.0) return;
    const uint64_t hz = std::clamp(static_cast<uint64_t>(std::llround(mhz * 1e6)),
                                   rf::kMinFreqHz,
                                   rf::kMaxFreqHz);
    if (m_targetFreqHz == hz) return;
    m_targetFreqHz = hz;
    if (!m_tuneRunning) {
        m_tuneFreqHz = hz;
        emit tuneChanged();
    }
    emit targetChanged();
    if (!m_lastRawSweep.freqsHz.isEmpty()) {
        processAntennaSweep(m_lastRawSweep);
    }
}

void Backend::resetTargetToMode() {
    m_targetFreqHz = rf::modeTargetHz(m_bandIndex, m_subMode, m_ituRegion);
    emit targetChanged();
    if (!m_lastRawSweep.freqsHz.isEmpty()) {
        processAntennaSweep(m_lastRawSweep);
    }
}

void Backend::nudgeTarget(int steps) {
    if (steps == 0) return;
    const uint64_t lo = rf::bandLoHz(m_bandIndex, m_ituRegion);
    const uint64_t hi = rf::bandHiHz(m_bandIndex, m_ituRegion);
    const uint64_t span = (hi > lo) ? (hi - lo) : 100'000ULL;

    uint64_t stepHz = 10'000ULL;
    if (span <= 100'000ULL) stepHz = 5'000ULL;
    else if (span <= 500'000ULL) stepHz = 10'000ULL;
    else if (span <= 5'000'000ULL) stepHz = 50'000ULL;
    else if (span <= 50'000'000ULL) stepHz = 250'000ULL;
    else stepHz = 1'000'000ULL;

    const auto range = rf::sweepRangeForBand(m_bandIndex, m_ituRegion);
    const int64_t delta = static_cast<int64_t>(steps) * static_cast<int64_t>(stepHz);
    const int64_t candidate = static_cast<int64_t>(m_targetFreqHz) + delta;
    m_targetFreqHz = static_cast<uint64_t>(
        std::clamp(candidate, static_cast<int64_t>(range.startHz), static_cast<int64_t>(range.stopHz)));
    emit targetChanged();
    if (!m_lastRawSweep.freqsHz.isEmpty()) {
        processAntennaSweep(m_lastRawSweep);
    }
}

void Backend::setMarkerIndex(int idx) {
    const int n = static_cast<int>(m_lastCalSweep.freqsHz.size());
    if (n <= 0) return;
    const int clamped = std::clamp(idx, 0, n - 1);
    if (m_markerIndex == clamped) return;
    m_markerIndex = clamped;
    updateMarkerDisplay();
}

// -----------------------------------------------------------------------------
// Live Tune Mode
// -----------------------------------------------------------------------------
void Backend::startTune() {
    if (!m_connected || m_tuneRunning) return;
    if (m_tuneFreqHz < rf::kMinFreqHz) {
        m_tuneFreqHz = m_targetFreqHz;
    }
    m_tuneRunning = true;
    m_tuneInFlight = false;
    m_cancel->store(false, std::memory_order_relaxed);
    emit tuneChanged();
    scheduleNextTuneSample();
}

void Backend::stopTune() {
    if (!m_tuneRunning && !m_tuneTimer.isActive()) return;
    m_tuneTimer.stop();
    m_tuneRunning = false;
    m_tuneInFlight = false;
    emit tuneChanged();
}

void Backend::setTuneFreqMHz(double mhz) {
    if (!std::isfinite(mhz) || mhz <= 0.0) return;
    const uint64_t hz = std::clamp(static_cast<uint64_t>(std::llround(mhz * 1e6)),
                                   rf::kMinFreqHz,
                                   rf::kMaxFreqHz);
    if (m_tuneFreqHz == hz) return;
    m_tuneFreqHz = hz;
    emit tuneChanged();
}

void Backend::stepTuneFreq(int dir) {
    if (dir == 0) return;
    const int64_t stepHz = static_cast<int64_t>(std::llround(m_tuneStepKHz * 1e3));
    const int64_t candidate = static_cast<int64_t>(m_tuneFreqHz) + static_cast<int64_t>(dir) * stepHz;
    m_tuneFreqHz = static_cast<uint64_t>(
        std::clamp(candidate, static_cast<int64_t>(rf::kMinFreqHz), static_cast<int64_t>(rf::kMaxFreqHz)));
    emit tuneChanged();
}

void Backend::cycleTuneStep() {
    m_tuneStepIdx = (m_tuneStepIdx + 1) % kTuneStepCount;
    m_tuneStepKHz = kTuneStepsKHz[m_tuneStepIdx];
    emit tuneChanged();
}

void Backend::scheduleNextTuneSample() {
    if (!m_tuneRunning || !m_connected || m_tuneInFlight) return;
    m_tuneInFlight = true;

    const uint64_t freqHz = m_tuneFreqHz;
    const bool sim = m_simulating;
    const uint32_t seed = ++m_simTick;
    const uint64_t gen = m_requestGen;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, freqHz, sim, seed]() {
            VnaSweepData data;
            QString err;
            bool ok = false;
            constexpr int kTunePts = 11;
            if (sim) {
                data = VnaProtocol::simulateSweep(freqHz, freqHz, kTunePts, SimTarget::Antenna, seed);
                ok = true;
            } else {
                ok = m_vna->sweepHardware(freqHz, freqHz, kTunePts, 1, data, &err);
            }

            QMetaObject::invokeMethod(
                this,
                [this, gen, ok, data, err]() {
                    m_tuneInFlight = false;
                    if (m_shuttingDown || gen != m_requestGen) return;
                    if (!ok || data.gammas.isEmpty()) {
                        if (!err.isEmpty()) setStatusError(err);
                        if (m_tuneRunning) m_tuneTimer.start(250);
                        return;
                    }

                    const auto calGammas = applyCalibrationIfAvailable(data.freqsHz, data.gammas);
                    std::complex<double> avgG{ 0.0, 0.0 };
                    for (const auto &g : calGammas) avgG += g;
                    avgG /= static_cast<double>(calGammas.size());

                    const double z0 = static_cast<double>(m_refImpedance);
                    const auto gRef = rf::reReferenceGamma(avgG, z0);
                    const double s = rf::gammaToSwr(gRef);
                    const auto z = rf::gammaToImpedance(gRef, z0);
                    const double rl = rf::gammaToReturnLossDb(gRef);

                    m_tuneSwr = safeDouble(s, 99.9);
                    m_tuneSwrText = rf::formatSwr(s);
                    m_tuneImpedanceText = rf::formatImpedance(z.real(), z.imag());
                    m_tuneRlText = QStringLiteral("%1 dB").arg(rl, 0, 'f', 1);
                    emit tuneChanged();

                    if (m_tuneRunning) {
                        m_tuneTimer.start();
                    }
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------
// Multi-Band Scan
// -----------------------------------------------------------------------------
void Backend::runMultiBandScan(int group) {
    if (!m_connected) return;
    stopTune();

    m_multiBandGroup = std::clamp(group, 0, 2);
    m_multiBandResults.clear();
    m_multiBandProgress = 0.0;
    emit multiBandChanged();

    QVector<int> targetBands;
    for (const auto &b : rf::bandPresets()) {
        if (m_multiBandGroup == 0 && b.group != QStringLiteral("HF")) continue;
        if (m_multiBandGroup == 1 && b.group != QStringLiteral("VHF/UHF")) continue;
        targetBands.push_back(b.index);
    }
    if (targetBands.isEmpty()) return;

    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setSweeping(true);
    setStatusError({});

    const bool sim = m_simulating;
    const int itu = m_ituRegion;
    const uint32_t baseSeed = ++m_simTick;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, targetBands, sim, itu, baseSeed]() {
            const int total = static_cast<int>(targetBands.size());
            for (int i = 0; i < total; ++i) {
                if (m_cancel->load(std::memory_order_relaxed)) break;
                const int bIdx = targetBands[i];
                const auto range = rf::sweepRangeForBand(bIdx, itu);

                VnaSweepData data;
                QString err;
                bool ok = false;
                if (sim) {
                    data = VnaProtocol::simulateSweep(range.startHz,
                                                      range.stopHz,
                                                      kMultiBandPoints,
                                                      SimTarget::Antenna,
                                                      baseSeed + static_cast<uint32_t>(i));
                    ok = true;
                } else {
                    ok = m_vna->sweepHardware(range.startHz, range.stopHz, kMultiBandPoints, 1, data, &err);
                }

                const double progress = static_cast<double>(i + 1) / static_cast<double>(total);
                const bool isLast = (i == total - 1);

                QMetaObject::invokeMethod(
                    this,
                    [this, gen, bIdx, ok, data, err, progress, isLast]() {
                        if (m_shuttingDown || gen != m_requestGen) return;
                        if (ok) {
                            const auto calGammas = applyCalibrationIfAvailable(data.freqsHz, data.gammas);
                            const uint64_t centerHz = rf::bandCenterHz(bIdx, m_ituRegion);
                            const auto analysis = rf::analyzeAntennaSweep(
                                data.freqsHz, calGammas, centerHz, static_cast<double>(m_refImpedance));

                            const bool isOpen = (analysis.flags & rf::FlagOpen) != 0;
                            const bool isFlat = (analysis.flags & rf::FlagFlat) != 0;

                            QVariantMap row;
                            row.insert(QStringLiteral("bandIndex"), bIdx);
                            row.insert(QStringLiteral("name"), rf::bandPresets()[bIdx].name);
                            row.insert(QStringLiteral("bestSwr"), safeDouble(analysis.bestSwr, 99.9));
                            row.insert(QStringLiteral("bestSwrText"), rf::formatSwr(analysis.bestSwr));
                            row.insert(QStringLiteral("bestFreqText"),
                                       isOpen ? QStringLiteral("--") : rf::formatFrequency(analysis.bestFreqHz));
                            row.insert(QStringLiteral("verdict"), rf::swrVerdict(analysis.bestSwr, isOpen, isFlat));
                            row.insert(QStringLiteral("stars"), analysis.stars);
                            m_multiBandResults.push_back(row);
                        } else if (!err.isEmpty()) {
                            setStatusError(err);
                        }
                        m_multiBandProgress = progress;
                        emit multiBandChanged();
                        if (isLast) {
                            setSweeping(false);
                        }
                    },
                    Qt::QueuedConnection);

                if (!ok) {
                    QMetaObject::invokeMethod(
                        this,
                        [this, gen]() {
                            if (!m_shuttingDown && gen == m_requestGen) setSweeping(false);
                        },
                        Qt::QueuedConnection);
                    break;
                }
            }
        },
        Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------
// Cable Check & Coax Test
// -----------------------------------------------------------------------------
void Backend::setCoaxPreset(int idx) {
    const auto &presets = rf::coaxPresets();
    if (presets.isEmpty()) return;
    const int clamped = std::clamp(idx, 0, static_cast<int>(presets.size()) - 1);
    if (m_coaxPresetIndex == clamped) return;
    m_coaxPresetIndex = clamped;
    emit cableChanged();
    if (!m_lastCableRawSweep.freqsHz.isEmpty()) {
        recomputeCableDisplay();
    }
}

void Backend::setCustomVf(double vf) {
    if (!std::isfinite(vf)) return;
    const double clamped = std::clamp(vf, 0.1, 1.0);
    if (std::abs(m_customVf - clamped) < 1e-6) return;
    m_customVf = clamped;
    emit cableChanged();
    if (!m_lastCableRawSweep.freqsHz.isEmpty()) {
        recomputeCableDisplay();
    }
}

void Backend::runCableCheck() {
    if (!m_connected) return;
    stopTune();

    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setSweeping(true);
    setStatusError({});

    const bool sim = m_simulating;
    const uint32_t seed = ++m_simTick;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, sim, seed]() {
            VnaSweepData data;
            QString err;
            bool ok = false;
            if (sim) {
                data = VnaProtocol::simulateSweep(kCableStartHz, kCableStopHz, kCableSweepPoints, SimTarget::CableOpen, seed);
                ok = true;
            } else {
                ok = m_vna->sweepHardware(kCableStartHz, kCableStopHz, kCableSweepPoints, 2, data, &err);
            }

            QMetaObject::invokeMethod(
                this,
                [this, gen, ok, data, err]() {
                    if (m_shuttingDown || gen != m_requestGen) return;
                    setSweeping(false);
                    if (!ok) {
                        setStatusError(err.isEmpty() ? QStringLiteral("Cable check sweep failed") : err);
                        return;
                    }
                    m_lastCableRawSweep = data;
                    recomputeCableDisplay();
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

void Backend::recomputeCableDisplay() {
    if (m_lastCableRawSweep.freqsHz.isEmpty()) return;
    const auto calGammas = applyCalibrationIfAvailable(m_lastCableRawSweep.freqsHz, m_lastCableRawSweep.gammas);
    const auto res = rf::analyzeCableCheck(m_lastCableRawSweep.freqsHz, calGammas, activeVf());

    if (!res.valid) {
        m_cableLengthText = QStringLiteral("--");
        m_cableEndState = QStringLiteral("--");
        m_cableWarning = res.warning;
        m_cableLosses.clear();
    } else {
        m_cableLengthText = QStringLiteral("%1 m (%2 ft)")
                                .arg(res.lengthM, 0, 'f', 2)
                                .arg(res.lengthFt, 0, 'f', 1);
        m_cableEndState = res.endState;
        m_cableWarning = res.warning;

        QVariantList losses;
        losses.reserve(res.losses.size());
        for (const auto &l : res.losses) {
            QVariantMap item;
            item.insert(QStringLiteral("band"), l.band);
            item.insert(QStringLiteral("freqMHz"), l.freqMHz);
            item.insert(QStringLiteral("lossDb"), std::round(l.lossDb * 100.0) / 100.0);
            item.insert(QStringLiteral("highLoss"), l.highLoss);
            losses.push_back(item);
        }
        m_cableLosses = std::move(losses);
    }
    emit cableChanged();
}

void Backend::startCoaxTest() {
    m_coaxTestStep = 0;
    m_coaxOpenSweep = VnaSweepData{};
    m_coaxShortSweep = VnaSweepData{};
    m_coaxZ0Text = QStringLiteral("--");
    m_coaxVfText = QStringLiteral("--");
    m_coaxStatusText = QStringLiteral("Step 1/2: Leave far end OPEN, then capture.");
    emit coaxTestChanged();
}

void Backend::captureCoaxOpen() {
    if (!m_connected) return;
    stopTune();

    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setSweeping(true);
    setStatusError({});

    const bool sim = m_simulating;
    const uint32_t seed = ++m_simTick;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, sim, seed]() {
            VnaSweepData data;
            QString err;
            bool ok = false;
            if (sim) {
                data = VnaProtocol::simulateSweep(kCoaxTestStartHz, kCoaxTestStopHz, kCoaxTestPoints, SimTarget::CableOpen, seed);
                ok = true;
            } else {
                ok = m_vna->sweepHardware(kCoaxTestStartHz, kCoaxTestStopHz, kCoaxTestPoints, 2, data, &err);
            }

            QMetaObject::invokeMethod(
                this,
                [this, gen, ok, data, err]() {
                    if (m_shuttingDown || gen != m_requestGen) return;
                    setSweeping(false);
                    if (!ok) {
                        setStatusError(err.isEmpty() ? QStringLiteral("Coax OPEN sweep failed") : err);
                        return;
                    }
                    m_coaxOpenSweep = data;
                    m_coaxTestStep = 1;
                    m_coaxStatusText = QStringLiteral("Step 2/2: SHORT the far end, then capture.");
                    emit coaxTestChanged();
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

void Backend::captureCoaxShort() {
    if (!m_connected || m_coaxOpenSweep.freqsHz.isEmpty()) return;
    stopTune();

    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setSweeping(true);
    setStatusError({});

    const bool sim = m_simulating;
    const uint32_t seed = ++m_simTick;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, sim, seed]() {
            VnaSweepData data;
            QString err;
            bool ok = false;
            if (sim) {
                data = VnaProtocol::simulateSweep(kCoaxTestStartHz, kCoaxTestStopHz, kCoaxTestPoints, SimTarget::CableShort, seed);
                ok = true;
            } else {
                ok = m_vna->sweepHardware(kCoaxTestStartHz, kCoaxTestStopHz, kCoaxTestPoints, 2, data, &err);
            }

            QMetaObject::invokeMethod(
                this,
                [this, gen, ok, data, err]() {
                    if (m_shuttingDown || gen != m_requestGen) return;
                    setSweeping(false);
                    if (!ok) {
                        setStatusError(err.isEmpty() ? QStringLiteral("Coax SHORT sweep failed") : err);
                        return;
                    }
                    m_coaxShortSweep = data;
                    m_coaxTestStep = 2;
                    recomputeCoaxTestDisplay();
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

void Backend::setCoaxKnownLengthM(double meters) {
    if (!std::isfinite(meters)) return;
    const double clamped = std::clamp(meters, 0.0, 500.0);
    if (std::abs(m_coaxKnownLengthM - clamped) < 1e-6) return;
    m_coaxKnownLengthM = clamped;
    if (m_coaxTestStep == 2) {
        recomputeCoaxTestDisplay();
    } else {
        emit coaxTestChanged();
    }
}

void Backend::recomputeCoaxTestDisplay() {
    if (m_coaxOpenSweep.freqsHz.isEmpty() || m_coaxShortSweep.freqsHz.isEmpty()) {
        emit coaxTestChanged();
        return;
    }

    const auto openCal = applyCalibrationIfAvailable(m_coaxOpenSweep.freqsHz, m_coaxOpenSweep.gammas);
    const auto shortCal = applyCalibrationIfAvailable(m_coaxShortSweep.freqsHz, m_coaxShortSweep.gammas);
    const auto res = rf::analyzeCoaxTest(m_coaxOpenSweep.freqsHz, openCal, shortCal, m_coaxKnownLengthM);

    if (!res.valid) {
        m_coaxZ0Text = QStringLiteral("--");
        m_coaxVfText = QStringLiteral("--");
        m_coaxStatusText = res.status;
    } else {
        m_coaxZ0Text = QStringLiteral("%1 \u03A9").arg(res.z0Ohms, 0, 'f', 1);
        m_coaxVfText = (res.vf > 0.0)
                           ? QStringLiteral("%1").arg(res.vf, 0, 'f', 2)
                           : QStringLiteral("--");
        m_coaxStatusText = res.status;
    }
    emit coaxTestChanged();
}

// -----------------------------------------------------------------------------
// 1-Port SOL Calibration Wizard
// -----------------------------------------------------------------------------
void Backend::startCalibration(int rangeIndex) {
    const auto &ranges = CalStore::ranges();
    if (ranges.isEmpty()) return;
    m_calRangeIndex = std::clamp(rangeIndex, 0, static_cast<int>(ranges.size()) - 1);
    m_calStep = 1; // Open
    m_calWarning.clear();
    m_calOpenSweep = VnaSweepData{};
    m_calShortSweep = VnaSweepData{};
    m_calLoadSweep = VnaSweepData{};
    m_calProgressText = QStringLiteral("Step 1/3: Connect OPEN standard to Port 1 (%1)")
                            .arg(ranges[m_calRangeIndex].name);
    emit calChanged();
}

void Backend::captureCalStep() {
    if (!m_connected || m_calStep < 1 || m_calStep > 3) return;
    stopTune();

    const auto &ranges = CalStore::ranges();
    const auto &range = ranges[m_calRangeIndex];
    const int step = m_calStep;

    ++m_requestGen;
    const uint64_t gen = m_requestGen;
    m_cancel->store(false, std::memory_order_relaxed);
    setSweeping(true);
    setStatusError({});
    m_calWarning.clear();
    emit calChanged();

    const bool sim = m_simulating;
    const uint32_t seed = ++m_simTick;
    SimTarget simTarget = SimTarget::CalOpen;
    if (step == 2) simTarget = SimTarget::CalShort;
    else if (step == 3) simTarget = SimTarget::CalLoad;

    QMetaObject::invokeMethod(
        m_worker,
        [this, gen, range, step, sim, simTarget, seed]() {
            VnaSweepData data;
            QString err;
            bool ok = false;
            if (sim) {
                data = VnaProtocol::simulateSweep(range.startHz, range.stopHz, kCalSweepPoints, simTarget, seed);
                ok = true;
            } else {
                ok = m_vna->sweepHardware(range.startHz, range.stopHz, kCalSweepPoints, 2, data, &err);
            }

            QMetaObject::invokeMethod(
                this,
                [this, gen, range, step, ok, data, err]() {
                    if (m_shuttingDown || gen != m_requestGen) return;
                    setSweeping(false);
                    if (!ok) {
                        setStatusError(err.isEmpty() ? QStringLiteral("Calibration sweep failed") : err);
                        return;
                    }

                    if (step == 1) {
                        const auto check = rf::checkOpenStandard(data.gammas);
                        if (!check.ok) {
                            m_calWarning = check.warning;
                            emit calChanged();
                            return;
                        }
                        m_calOpenSweep = data;
                        m_calStep = 2;
                        m_calProgressText = QStringLiteral("Step 2/3: Connect SHORT standard to Port 1 (%1)")
                                                .arg(range.name);
                        emit calChanged();
                    } else if (step == 2) {
                        const auto check = rf::checkShortStandard(data.gammas, m_calOpenSweep.gammas);
                        if (!check.ok) {
                            m_calWarning = check.warning;
                            emit calChanged();
                            return;
                        }
                        m_calShortSweep = data;
                        m_calStep = 3;
                        m_calProgressText = QStringLiteral("Step 3/3: Connect 50 \u03A9 LOAD standard to Port 1 (%1)")
                                                .arg(range.name);
                        emit calChanged();
                    } else if (step == 3) {
                        const auto check = rf::checkLoadStandard(data.gammas,
                                                                 m_calOpenSweep.gammas,
                                                                 m_calShortSweep.gammas);
                        if (!check.ok) {
                            m_calWarning = check.warning;
                            emit calChanged();
                            return;
                        }
                        m_calLoadSweep = data;
                        const auto cal = rf::computeSolCalibration(range.index,
                                                                   range.name,
                                                                   m_calOpenSweep.freqsHz,
                                                                   m_calOpenSweep.gammas,
                                                                   m_calShortSweep.gammas,
                                                                   m_calLoadSweep.gammas);
                        if (!m_calStore.upsert(cal)) {
                            m_calWarning = QStringLiteral("Failed to save calibration to disk.");
                            emit calChanged();
                            return;
                        }

                        m_calStep = 4;
                        m_calProgressText = QStringLiteral("Calibration saved for %1").arg(range.name);
                        rebuildCalRanges();
                        updateCalStatusForCurrentBand();
                        if (!m_lastRawSweep.freqsHz.isEmpty()) {
                            processAntennaSweep(m_lastRawSweep);
                        }
                    }
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

void Backend::cancelCalibration() {
    m_calStep = 0;
    m_calWarning.clear();
    m_calOpenSweep = VnaSweepData{};
    m_calShortSweep = VnaSweepData{};
    m_calLoadSweep = VnaSweepData{};
    m_calProgressText = QStringLiteral("Select a frequency range to calibrate.");
    emit calChanged();
}

void Backend::deleteCalibration(int rangeIndex) {
    m_calStore.removeRange(rangeIndex);
    rebuildCalRanges();
    updateCalStatusForCurrentBand();
    if (!m_lastRawSweep.freqsHz.isEmpty()) {
        processAntennaSweep(m_lastRawSweep);
    }
}
