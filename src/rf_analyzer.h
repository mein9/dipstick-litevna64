#pragma once

#include <QString>
#include <QVector>

#include <complex>
#include <cstdint>

namespace rf {

inline constexpr uint64_t kMinFreqHz = 50'000ULL;
inline constexpr uint64_t kMaxFreqHz = 6'300'000'000ULL;
inline constexpr double kSpeedOfLight = 299'792'458.0;

enum class SubMode : int {
    Band = 0,
    Cw = 1,
    Digital = 2,
    Ssb = 3,
    Am = 4,
    Fm = 5,
    Count = 6
};

struct BandPreset {
    int index = 0;
    QString name;
    QString group; // "HF", "VHF/UHF", "LoRa/ISM", "SHF", "Other"
    uint64_t loHz = 0;
    uint64_t hiHz = 0;
};

struct CoaxPreset {
    int index = 0;
    QString name;
    double vf = 0.66;
    bool isCustom = false;
};

struct SweepRange {
    uint64_t startHz = kMinFreqHz;
    uint64_t stopHz = kMaxFreqHz;
};

enum SweepFlags : uint32_t {
    FlagNone     = 0x00,
    FlagDipBelow = 0x01,
    FlagDipAbove = 0x02,
    FlagBwValid  = 0x04,
    FlagBwEdgeLo = 0x08,
    FlagBwEdgeHi = 0x10,
    FlagFlat     = 0x20,
    FlagOpen     = 0x40,
    FlagValid    = 0x80
};

struct SweepAnalysis {
    uint32_t flags = FlagNone;
    int bestIndex = 0;
    uint64_t bestFreqHz = 0;
    double bestSwr = 0.0;
    double bestR = 0.0;
    double bestX = 0.0;

    uint64_t targetFreqHz = 0;
    double targetSwr = 0.0;
    double targetR = 0.0;
    double targetX = 0.0;
    double targetRlDb = 0.0;

    uint64_t bwLoHz = 0;
    uint64_t bwHiHz = 0;
    uint64_t bwHz = 0;

    QString verdict;
    int stars = 0;
    QString trimHint;
    QString trimDetail;
};

struct SolCalibration {
    int rangeIndex = -1;
    QString name;
    uint64_t startHz = 0;
    uint64_t stopHz = 0;
    QString timestamp;
    QVector<uint64_t> freqsHz;
    QVector<std::complex<double>> e00;    // Directivity
    QVector<std::complex<double>> e11;    // Source match
    QVector<std::complex<double>> deltaE; // Tracking (e10 * e01)

    bool isValid() const;
    bool covers(uint64_t loHz, uint64_t hiHz) const;
    std::complex<double> apply(uint64_t freqHz, std::complex<double> rawGamma) const;
};

struct CalCheckResult {
    bool ok = true;
    QString warning;
};

struct CableBandLoss {
    QString band;
    double freqMHz = 0.0;
    double lossDb = 0.0;
    bool highLoss = false;
};

struct CableCheckResult {
    bool valid = false;
    bool isLoaded = false;
    bool isAliased = false;
    bool isShort = false;
    double delaySec = 0.0; // Round-trip delay
    double lengthM = 0.0;
    double lengthFt = 0.0;
    QString endState;
    QString warning;
    QVector<CableBandLoss> losses;
};

struct CoaxTestResult {
    bool valid = false;
    double z0Ohms = 0.0;
    double vf = 0.0;
    double delaySec = 0.0; // Round-trip delay
    QString status;
};

// Band & mode helpers
const QVector<BandPreset> &bandPresets();
int bandCount();
uint64_t bandLoHz(int bandIndex, int ituRegion);
uint64_t bandHiHz(int bandIndex, int ituRegion);
uint64_t bandCenterHz(int bandIndex, int ituRegion);
uint64_t modeTargetHz(int bandIndex, int subMode, int ituRegion);
QString subModeName(int subMode);
int nextValidSubMode(int bandIndex, int currentSubMode, int ituRegion, int dir = 1);
SweepRange sweepRangeForBand(int bandIndex, int ituRegion);

// Coax presets
const QVector<CoaxPreset> &coaxPresets();

// Core RF conversions
std::complex<double> reReferenceGamma(std::complex<double> gamma50, double z0Ohms);
double gammaToSwr(std::complex<double> gamma);
double gammaToReturnLossDb(std::complex<double> gamma);
std::complex<double> gammaToImpedance(std::complex<double> gamma, double refZ0 = 50.0);

// Formatting & scoring helpers
int swrStars(double swr);
QString swrVerdict(double swr, bool isOpen = false, bool isFlat = false);
QString formatFrequency(uint64_t hz);
QString formatBandwidth(uint64_t hz, bool edgeOverflow = false);
QString formatSwr(double swr);
QString formatImpedance(double r, double x);

// Antenna sweep analysis
SweepAnalysis analyzeAntennaSweep(const QVector<uint64_t> &freqsHz,
                                  const QVector<std::complex<double>> &gammas50,
                                  uint64_t targetHz,
                                  double refZ0 = 50.0);

// 1-port SOL calibration math & sanity checks
SolCalibration computeSolCalibration(int rangeIndex,
                                     const QString &rangeName,
                                     const QVector<uint64_t> &freqsHz,
                                     const QVector<std::complex<double>> &measOpen,
                                     const QVector<std::complex<double>> &measShort,
                                     const QVector<std::complex<double>> &measLoad,
                                     const QString &timestamp = {});

CalCheckResult checkOpenStandard(const QVector<std::complex<double>> &measOpen);
CalCheckResult checkShortStandard(const QVector<std::complex<double>> &measShort,
                                  const QVector<std::complex<double>> &measOpen);
CalCheckResult checkLoadStandard(const QVector<std::complex<double>> &measLoad,
                                 const QVector<std::complex<double>> &measOpen,
                                 const QVector<std::complex<double>> &measShort);

// Cable Check & Coax Test
CableCheckResult analyzeCableCheck(const QVector<uint64_t> &freqsHz,
                                   const QVector<std::complex<double>> &gammas50,
                                   double vf);

CoaxTestResult analyzeCoaxTest(const QVector<uint64_t> &freqsHz,
                               const QVector<std::complex<double>> &openGammas50,
                               const QVector<std::complex<double>> &shortGammas50,
                               double knownLengthM = 0.0);

} // namespace rf
