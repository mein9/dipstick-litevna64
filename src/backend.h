#pragma once

#include "cal_store.h"
#include "rf_analyzer.h"
#include "vna_protocol.h"

#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>
#include <QVariantList>
#include <QVector>

#include <atomic>
#include <complex>
#include <cstdint>
#include <memory>

class Backend : public QObject {
    Q_OBJECT

    // Mode & connection
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)
    Q_PROPERTY(bool simulating READ simulating NOTIFY connectionChanged)
    Q_PROPERTY(bool sweeping READ sweeping NOTIFY sweepingChanged)
    Q_PROPERTY(QString deviceLabel READ deviceLabel NOTIFY connectionChanged)
    Q_PROPERTY(QString portPath READ portPath NOTIFY connectionChanged)
    Q_PROPERTY(int batteryMv READ batteryMv NOTIFY batteryChanged)
    Q_PROPERTY(int batteryPct READ batteryPct NOTIFY batteryChanged)
    Q_PROPERTY(QString statusError READ statusError NOTIFY statusErrorChanged)

    // Radio / Band settings
    Q_PROPERTY(int ituRegion READ ituRegion NOTIFY settingsChanged)
    Q_PROPERTY(int refImpedance READ refImpedance NOTIFY settingsChanged)
    Q_PROPERTY(int bandIndex READ bandIndex NOTIFY bandChanged)
    Q_PROPERTY(int subMode READ subMode NOTIFY bandChanged)
    Q_PROPERTY(QVariantList bandNames READ bandNames NOTIFY bandNamesChanged)
    Q_PROPERTY(QString currentBandName READ currentBandName NOTIFY bandChanged)
    Q_PROPERTY(QString currentBandRangeText READ currentBandRangeText NOTIFY bandChanged)
    Q_PROPERTY(QString currentSubModeName READ currentSubModeName NOTIFY bandChanged)
    Q_PROPERTY(double bandLoMHz READ bandLoMHz NOTIFY bandChanged)
    Q_PROPERTY(double bandHiMHz READ bandHiMHz NOTIFY bandChanged)
    Q_PROPERTY(double targetFreqMHz READ targetFreqMHz NOTIFY targetChanged)

    // Antenna check analysis
    Q_PROPERTY(double targetSwr READ targetSwr NOTIFY analysisChanged)
    Q_PROPERTY(QString targetSwrText READ targetSwrText NOTIFY analysisChanged)
    Q_PROPERTY(QString verdict READ verdict NOTIFY analysisChanged)
    Q_PROPERTY(int stars READ stars NOTIFY analysisChanged)
    Q_PROPERTY(double bestSwr READ bestSwr NOTIFY analysisChanged)
    Q_PROPERTY(QString bestSwrText READ bestSwrText NOTIFY analysisChanged)
    Q_PROPERTY(double bestFreqMHz READ bestFreqMHz NOTIFY analysisChanged)
    Q_PROPERTY(QString bestFreqText READ bestFreqText NOTIFY analysisChanged)
    Q_PROPERTY(QString bw2to1Text READ bw2to1Text NOTIFY analysisChanged)
    Q_PROPERTY(QString impedanceText READ impedanceText NOTIFY analysisChanged)
    Q_PROPERTY(QString returnLossText READ returnLossText NOTIFY analysisChanged)
    Q_PROPERTY(QString trimHint READ trimHint NOTIFY analysisChanged)
    Q_PROPERTY(QString trimDetail READ trimDetail NOTIFY analysisChanged)
    Q_PROPERTY(QString calStatusText READ calStatusText NOTIFY calChanged)
    Q_PROPERTY(bool hasCalForCurrentBand READ hasCalForCurrentBand NOTIFY calChanged)

    // Chart sweep & marker
    Q_PROPERTY(QVariantList sweepPoints READ sweepPoints NOTIFY sweepPointsChanged)
    Q_PROPERTY(int markerIndex READ markerIndex NOTIFY markerChanged)
    Q_PROPERTY(QString markerFreqText READ markerFreqText NOTIFY markerChanged)
    Q_PROPERTY(QString markerSwrText READ markerSwrText NOTIFY markerChanged)
    Q_PROPERTY(QString markerImpedanceText READ markerImpedanceText NOTIFY markerChanged)
    Q_PROPERTY(QString markerRlText READ markerRlText NOTIFY markerChanged)

    // Live Tune mode
    Q_PROPERTY(bool tuneRunning READ tuneRunning NOTIFY tuneChanged)
    Q_PROPERTY(double tuneFreqMHz READ tuneFreqMHz NOTIFY tuneChanged)
    Q_PROPERTY(double tuneStepKHz READ tuneStepKHz NOTIFY tuneChanged)
    Q_PROPERTY(double tuneSwr READ tuneSwr NOTIFY tuneChanged)
    Q_PROPERTY(QString tuneSwrText READ tuneSwrText NOTIFY tuneChanged)
    Q_PROPERTY(QString tuneImpedanceText READ tuneImpedanceText NOTIFY tuneChanged)
    Q_PROPERTY(QString tuneRlText READ tuneRlText NOTIFY tuneChanged)

    // Multi-Band scan
    Q_PROPERTY(int multiBandGroup READ multiBandGroup NOTIFY multiBandChanged)
    Q_PROPERTY(QVariantList multiBandResults READ multiBandResults NOTIFY multiBandChanged)
    Q_PROPERTY(double multiBandProgress READ multiBandProgress NOTIFY multiBandChanged)

    // Cable Check & Coax Test
    Q_PROPERTY(int coaxPresetIndex READ coaxPresetIndex NOTIFY cableChanged)
    Q_PROPERTY(QVariantList coaxPresets READ coaxPresets NOTIFY coaxPresetsChanged)
    Q_PROPERTY(double customVf READ customVf NOTIFY cableChanged)
    Q_PROPERTY(QString cableLengthText READ cableLengthText NOTIFY cableChanged)
    Q_PROPERTY(QString cableEndState READ cableEndState NOTIFY cableChanged)
    Q_PROPERTY(QString cableWarning READ cableWarning NOTIFY cableChanged)
    Q_PROPERTY(QVariantList cableLosses READ cableLosses NOTIFY cableChanged)
    Q_PROPERTY(int coaxTestStep READ coaxTestStep NOTIFY coaxTestChanged)
    Q_PROPERTY(double coaxKnownLengthM READ coaxKnownLengthM NOTIFY coaxTestChanged)
    Q_PROPERTY(QString coaxZ0Text READ coaxZ0Text NOTIFY coaxTestChanged)
    Q_PROPERTY(QString coaxVfText READ coaxVfText NOTIFY coaxTestChanged)
    Q_PROPERTY(QString coaxStatusText READ coaxStatusText NOTIFY coaxTestChanged)

    // Calibration Wizard
    Q_PROPERTY(int calRangeIndex READ calRangeIndex NOTIFY calChanged)
    Q_PROPERTY(QVariantList calRanges READ calRanges NOTIFY calChanged)
    Q_PROPERTY(int calStep READ calStep NOTIFY calChanged)
    Q_PROPERTY(QString calWarning READ calWarning NOTIFY calChanged)
    Q_PROPERTY(QString calProgressText READ calProgressText NOTIFY calChanged)

public:
    explicit Backend(const QString &calStorePath = {},
                     bool forceSimulate = false,
                     QObject *parent = nullptr);
    ~Backend() override;

    // Mode & connection getters
    int mode() const { return m_mode; }
    bool connected() const { return m_connected; }
    bool simulating() const { return m_simulating; }
    bool sweeping() const { return m_sweeping; }
    QString deviceLabel() const { return m_deviceLabel; }
    QString portPath() const { return m_portPath; }
    int batteryMv() const { return m_batteryMv; }
    int batteryPct() const { return m_batteryPct; }
    QString statusError() const { return m_statusError; }

    // Radio / Band getters
    int ituRegion() const { return m_ituRegion; }
    int refImpedance() const { return m_refImpedance; }
    int bandIndex() const { return m_bandIndex; }
    int subMode() const { return m_subMode; }
    QVariantList bandNames() const { return m_bandNames; }
    QString currentBandName() const;
    QString currentBandRangeText() const;
    QString currentSubModeName() const;
    double bandLoMHz() const;
    double bandHiMHz() const;
    double targetFreqMHz() const { return static_cast<double>(m_targetFreqHz) / 1e6; }

    // Antenna check getters
    double targetSwr() const { return m_targetSwr; }
    QString targetSwrText() const { return m_targetSwrText; }
    QString verdict() const { return m_verdict; }
    int stars() const { return m_stars; }
    double bestSwr() const { return m_bestSwr; }
    QString bestSwrText() const { return m_bestSwrText; }
    double bestFreqMHz() const { return m_bestFreqMHz; }
    QString bestFreqText() const { return m_bestFreqText; }
    QString bw2to1Text() const { return m_bw2to1Text; }
    QString impedanceText() const { return m_impedanceText; }
    QString returnLossText() const { return m_returnLossText; }
    QString trimHint() const { return m_trimHint; }
    QString trimDetail() const { return m_trimDetail; }
    QString calStatusText() const { return m_calStatusText; }
    bool hasCalForCurrentBand() const { return m_hasCalForCurrentBand; }

    // Charts & marker getters
    QVariantList sweepPoints() const { return m_sweepPoints; }
    int markerIndex() const { return m_markerIndex; }
    QString markerFreqText() const { return m_markerFreqText; }
    QString markerSwrText() const { return m_markerSwrText; }
    QString markerImpedanceText() const { return m_markerImpedanceText; }
    QString markerRlText() const { return m_markerRlText; }

    // Tune getters
    bool tuneRunning() const { return m_tuneRunning; }
    double tuneFreqMHz() const { return static_cast<double>(m_tuneFreqHz) / 1e6; }
    double tuneStepKHz() const { return m_tuneStepKHz; }
    double tuneSwr() const { return m_tuneSwr; }
    QString tuneSwrText() const { return m_tuneSwrText; }
    QString tuneImpedanceText() const { return m_tuneImpedanceText; }
    QString tuneRlText() const { return m_tuneRlText; }

    // Multi-band getters
    int multiBandGroup() const { return m_multiBandGroup; }
    QVariantList multiBandResults() const { return m_multiBandResults; }
    double multiBandProgress() const { return m_multiBandProgress; }

    // Cable check & coax test getters
    int coaxPresetIndex() const { return m_coaxPresetIndex; }
    QVariantList coaxPresets() const { return m_coaxPresets; }
    double customVf() const { return m_customVf; }
    QString cableLengthText() const { return m_cableLengthText; }
    QString cableEndState() const { return m_cableEndState; }
    QString cableWarning() const { return m_cableWarning; }
    QVariantList cableLosses() const { return m_cableLosses; }
    int coaxTestStep() const { return m_coaxTestStep; }
    double coaxKnownLengthM() const { return m_coaxKnownLengthM; }
    QString coaxZ0Text() const { return m_coaxZ0Text; }
    QString coaxVfText() const { return m_coaxVfText; }
    QString coaxStatusText() const { return m_coaxStatusText; }

    // Calibration wizard getters
    int calRangeIndex() const { return m_calRangeIndex; }
    QVariantList calRanges() const { return m_calRanges; }
    int calStep() const { return m_calStep; }
    QString calWarning() const { return m_calWarning; }
    QString calProgressText() const { return m_calProgressText; }

    // QML invokables
    Q_INVOKABLE void setMode(int mode);
    Q_INVOKABLE void connectHardware();
    Q_INVOKABLE void toggleSimulator();
    Q_INVOKABLE void disconnectHardware();

    Q_INVOKABLE void triggerSweep();
    Q_INVOKABLE void selectBand(int index);
    Q_INVOKABLE void nextBand();
    Q_INVOKABLE void prevBand();
    Q_INVOKABLE void cycleSubMode();
    Q_INVOKABLE void setItuRegion(int region);
    Q_INVOKABLE void setRefImpedance(int ohms);
    Q_INVOKABLE void setTargetFreqMHz(double mhz);
    Q_INVOKABLE void resetTargetToMode();
    Q_INVOKABLE void nudgeTarget(int steps);
    Q_INVOKABLE void setMarkerIndex(int idx);

    Q_INVOKABLE void startTune();
    Q_INVOKABLE void stopTune();
    Q_INVOKABLE void setTuneFreqMHz(double mhz);
    Q_INVOKABLE void stepTuneFreq(int dir);
    Q_INVOKABLE void cycleTuneStep();

    Q_INVOKABLE void runMultiBandScan(int group);

    Q_INVOKABLE void setCoaxPreset(int idx);
    Q_INVOKABLE void setCustomVf(double vf);
    Q_INVOKABLE void runCableCheck();
    Q_INVOKABLE void startCoaxTest();
    Q_INVOKABLE void captureCoaxOpen();
    Q_INVOKABLE void captureCoaxShort();
    Q_INVOKABLE void setCoaxKnownLengthM(double meters);

    Q_INVOKABLE void startCalibration(int rangeIndex);
    Q_INVOKABLE void captureCalStep();
    Q_INVOKABLE void cancelCalibration();
    Q_INVOKABLE void deleteCalibration(int rangeIndex);

signals:
    void modeChanged();
    void connectionChanged();
    void sweepingChanged();
    void batteryChanged();
    void statusErrorChanged();
    void settingsChanged();
    void bandChanged();
    void bandNamesChanged();
    void targetChanged();
    void analysisChanged();
    void sweepPointsChanged();
    void markerChanged();
    void tuneChanged();
    void multiBandChanged();
    void cableChanged();
    void coaxPresetsChanged();
    void coaxTestChanged();
    void calChanged();

private:
    void rebuildBandNames();
    void rebuildCoaxPresets();
    void rebuildCalRanges();
    void updateCalStatusForCurrentBand();
    void setSweeping(bool active);
    void setStatusError(const QString &err);

    double activeVf() const;
    QVector<std::complex<double>> applyCalibrationIfAvailable(const QVector<uint64_t> &freqsHz,
                                                              const QVector<std::complex<double>> &rawGammas,
                                                              bool *appliedOut = nullptr) const;
    void processAntennaSweep(const VnaSweepData &rawSweep);
    void updateMarkerDisplay();
    void scheduleNextTuneSample();
    void recomputeCableDisplay();
    void recomputeCoaxTestDisplay();

    // Worker thread & VNA driver (VnaProtocol touched strictly on m_workerThread)
    QThread m_workerThread;
    QObject *m_worker = nullptr;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::unique_ptr<VnaProtocol> m_vna;
    bool m_shuttingDown = false;
    uint64_t m_requestGen = 0;
    uint32_t m_simTick = 1;

    CalStore m_calStore;

    // Mode & connection state
    int m_mode = 0;
    bool m_connected = false;
    bool m_simulating = false;
    bool m_sweeping = false;
    QString m_deviceLabel = QStringLiteral("No VNA detected");
    QString m_portPath;
    int m_batteryMv = 0;
    int m_batteryPct = 0;
    QString m_statusError;

    // Radio / Band state
    int m_ituRegion = 2;
    int m_refImpedance = 50;
    int m_bandIndex = 5; // 20m default
    int m_subMode = 0;   // BAND
    uint64_t m_targetFreqHz = 14'175'000ULL;
    QVariantList m_bandNames;

    // Cached raw sweep for instant re-analysis on Z0 / target / cal changes
    VnaSweepData m_lastRawSweep;
    VnaSweepData m_lastCalSweep;

    // Antenna check results
    double m_targetSwr = 0.0;
    QString m_targetSwrText = QStringLiteral("--");
    QString m_verdict = QStringLiteral("--");
    int m_stars = 0;
    double m_bestSwr = 0.0;
    QString m_bestSwrText = QStringLiteral("--");
    double m_bestFreqMHz = 0.0;
    QString m_bestFreqText = QStringLiteral("--");
    QString m_bw2to1Text = QStringLiteral("--");
    QString m_impedanceText = QStringLiteral("--");
    QString m_returnLossText = QStringLiteral("--");
    QString m_trimHint = QStringLiteral("READY");
    QString m_trimDetail = QStringLiteral("Press Sweep to measure");
    QString m_calStatusText = QStringLiteral("NO CAL");
    bool m_hasCalForCurrentBand = false;

    // Chart sweep & marker
    QVariantList m_sweepPoints;
    int m_markerIndex = 0;
    QString m_markerFreqText = QStringLiteral("--");
    QString m_markerSwrText = QStringLiteral("--");
    QString m_markerImpedanceText = QStringLiteral("--");
    QString m_markerRlText = QStringLiteral("--");

    // Tune mode
    QTimer m_tuneTimer;
    bool m_tuneRunning = false;
    bool m_tuneInFlight = false;
    uint64_t m_tuneFreqHz = 14'175'000ULL;
    int m_tuneStepIdx = 2; // 10 kHz
    double m_tuneStepKHz = 10.0;
    double m_tuneSwr = 0.0;
    QString m_tuneSwrText = QStringLiteral("--");
    QString m_tuneImpedanceText = QStringLiteral("--");
    QString m_tuneRlText = QStringLiteral("--");

    // Multi-band scan
    int m_multiBandGroup = 0;
    QVariantList m_multiBandResults;
    double m_multiBandProgress = 0.0;

    // Cable check & coax test
    int m_coaxPresetIndex = 0; // RG-58
    QVariantList m_coaxPresets;
    double m_customVf = 0.66;
    VnaSweepData m_lastCableRawSweep;
    QString m_cableLengthText = QStringLiteral("--");
    QString m_cableEndState = QStringLiteral("--");
    QString m_cableWarning;
    QVariantList m_cableLosses;

    int m_coaxTestStep = 0; // 0=Idle, 1=OpenDone, 2=Done
    double m_coaxKnownLengthM = 0.0;
    VnaSweepData m_coaxOpenSweep;
    VnaSweepData m_coaxShortSweep;
    QString m_coaxZ0Text = QStringLiteral("--");
    QString m_coaxVfText = QStringLiteral("--");
    QString m_coaxStatusText = QStringLiteral("Leave far end OPEN to begin.");

    // Calibration wizard
    int m_calRangeIndex = 0;
    QVariantList m_calRanges;
    int m_calStep = 0; // 0=Idle, 1=Open, 2=Short, 3=Load, 4=Done
    QString m_calWarning;
    QString m_calProgressText = QStringLiteral("Select a frequency range to calibrate.");
    VnaSweepData m_calOpenSweep;
    VnaSweepData m_calShortSweep;
    VnaSweepData m_calLoadSweep;
};
