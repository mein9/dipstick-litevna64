#include "rf_analyzer.h"

#include <QDateTime>

#include <algorithm>
#include <cmath>
#include <limits>

namespace rf {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSwrOk = 2.0;
constexpr double kFlatDelta = 0.05;

struct ItuEdgeOverride {
    int band;
    int region;
    uint64_t loHz;
    uint64_t hiHz;
};

constexpr ItuEdgeOverride kItuEdgeOverrides[] = {
    {  0, 1,   1'810'000ULL,   2'000'000ULL }, // 160m R1
    {  1, 1,   3'500'000ULL,   3'800'000ULL }, // 80m R1
    {  2, 1,   5'258'500ULL,   5'406'500ULL }, // 60m R1
    {  3, 1,   7'000'000ULL,   7'200'000ULL }, // 40m R1
    { 10, 1,  50'000'000ULL,  52'000'000ULL }, // 6m R1
    { 11, 1, 144'000'000ULL, 146'000'000ULL }, // 2m R1
    { 13, 1, 430'000'000ULL, 440'000'000ULL }, // 70cm R1
    {  1, 3,   3'500'000ULL,   3'900'000ULL }, // 80m R3
    {  3, 3,   7'000'000ULL,   7'200'000ULL }, // 40m R3
    { 13, 3, 420'000'000ULL, 440'000'000ULL }, // 70cm R3
};

// Operating-mode targets [region 0=R1, 1=R2, 2=R3][band 0..27][mode 0=CW..4=FM]
constexpr uint64_t kModeTargets[3][28][5] = {
    { // Region 1 (Europe / Africa)
        /* 0: 160m       */ {     1'824'000ULL,     1'839'000ULL,     1'921'500ULL,     1'855'000ULL,               0ULL },
        /* 1: 80m        */ {     3'535'000ULL,     3'585'000ULL,     3'700'000ULL,               0ULL,               0ULL },
        /* 2: 60m        */ {     5'360'500ULL,     5'360'500ULL,     5'359'000ULL,               0ULL,               0ULL },
        /* 3: 40m        */ {     7'020'000ULL,     7'074'000ULL,     7'125'000ULL,               0ULL,               0ULL },
        /* 4: 30m        */ {    10'115'000ULL,    10'140'000ULL,               0ULL,               0ULL,               0ULL },
        /* 5: 20m        */ {    14'035'000ULL,    14'084'500ULL,    14'231'000ULL,    14'286'000ULL,               0ULL },
        /* 6: 17m        */ {    18'084'000ULL,    18'105'000ULL,    18'139'000ULL,               0ULL,               0ULL },
        /* 7: 15m        */ {    21'035'000ULL,    21'090'000ULL,    21'300'500ULL,               0ULL,               0ULL },
        /* 8: 12m        */ {    24'905'000ULL,    24'925'000ULL,    24'960'000ULL,               0ULL,               0ULL },
        /* 9: 10m        */ {    28'035'000ULL,    28'110'000ULL,    28'660'000ULL,    29'100'000ULL,    29'600'000ULL },
        /* 10: 6m        */ {    50'050'000ULL,    50'300'000ULL,    50'200'000ULL,               0ULL,    51'510'000ULL },
        /* 11: 2m        */ {   144'075'000ULL,   144'900'000ULL,   144'300'000ULL,               0ULL,   145'500'000ULL },
        /* 12: 1.25m     */ {   222'075'000ULL,   223'580'000ULL,   222'100'000ULL,               0ULL,   223'500'000ULL },
        /* 13: 70cm      */ {   432'085'000ULL,               0ULL,   432'200'000ULL,               0ULL,   433'500'000ULL },
        /* 14: 33cm      */ {   902'100'000ULL,               0ULL,   902'100'000ULL,               0ULL,   927'500'000ULL },
        /* 15: 23cm      */ { 1'296'100'000ULL,               0ULL, 1'296'100'000ULL,               0ULL, 1'294'500'000ULL },
        /* 16: LoRa 433  */ {               0ULL,   433'920'000ULL,               0ULL,               0ULL,               0ULL },
        /* 17: LoRa 868  */ {               0ULL,   866'500'000ULL,               0ULL,               0ULL,               0ULL },
        /* 18: LoRa 915  */ {               0ULL,   915'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 19: Airband   */ {               0ULL,               0ULL,               0ULL,   127'500'000ULL,               0ULL },
        /* 20: MURS      */ {               0ULL,               0ULL,               0ULL,               0ULL,   153'210'000ULL },
        /* 21: Marine    */ {               0ULL,               0ULL,               0ULL,               0ULL,   159'012'500ULL },
        /* 22: GMRS/FRS  */ {               0ULL,               0ULL,               0ULL,               0ULL,   465'137'500ULL },
        /* 23: CB        */ {               0ULL,               0ULL,    27'385'000ULL,    27'185'000ULL,               0ULL },
        /* 24: ADS-B 978 */ {               0ULL,   978'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 25: ADS-B 1090*/ {               0ULL, 1'090'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 26: 2.4G ISM  */ {               0ULL, 2'442'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 27: 5.8G ISM  */ {               0ULL, 5'800'000'000ULL,               0ULL,               0ULL,               0ULL },
    },
    { // Region 2 (Americas)
        /* 0: 160m       */ {     1'821'500ULL,     1'805'000ULL,     1'921'500ULL,     1'885'000ULL,               0ULL },
        /* 1: 80m        */ {     3'535'000ULL,     3'585'000ULL,     3'800'000ULL,     3'885'000ULL,               0ULL },
        /* 2: 60m        */ {     5'360'500ULL,     5'360'500ULL,     5'359'000ULL,               0ULL,               0ULL },
        /* 3: 40m        */ {     7'035'000ULL,     7'097'500ULL,     7'212'500ULL,     7'290'000ULL,               0ULL },
        /* 4: 30m        */ {    10'115'000ULL,    10'140'000ULL,               0ULL,               0ULL,               0ULL },
        /* 5: 20m        */ {    14'035'000ULL,    14'082'500ULL,    14'250'000ULL,    14'286'000ULL,               0ULL },
        /* 6: 17m        */ {    18'084'000ULL,    18'105'000ULL,    18'139'000ULL,               0ULL,               0ULL },
        /* 7: 15m        */ {    21'035'000ULL,    21'090'000ULL,    21'325'000ULL,               0ULL,               0ULL },
        /* 8: 12m        */ {    24'905'000ULL,    24'925'000ULL,    24'960'000ULL,               0ULL,               0ULL },
        /* 9: 10m        */ {    28'035'000ULL,    28'110'000ULL,    28'650'000ULL,    29'100'000ULL,    29'600'000ULL },
        /* 10: 6m        */ {    50'050'000ULL,    50'700'000ULL,    50'200'000ULL,               0ULL,    52'525'000ULL },
        /* 11: 2m        */ {   144'050'000ULL,   145'000'000ULL,   144'200'000ULL,               0ULL,   146'520'000ULL },
        /* 12: 1.25m     */ {   222'075'000ULL,   223'580'000ULL,   222'100'000ULL,               0ULL,   223'500'000ULL },
        /* 13: 70cm      */ {   432'085'000ULL,               0ULL,   432'100'000ULL,               0ULL,   446'000'000ULL },
        /* 14: 33cm      */ {   902'100'000ULL,               0ULL,   902'100'000ULL,               0ULL,   927'500'000ULL },
        /* 15: 23cm      */ { 1'296'100'000ULL,               0ULL, 1'296'100'000ULL,               0ULL, 1'294'500'000ULL },
        /* 16: LoRa 433  */ {               0ULL,   433'920'000ULL,               0ULL,               0ULL,               0ULL },
        /* 17: LoRa 868  */ {               0ULL,   866'500'000ULL,               0ULL,               0ULL,               0ULL },
        /* 18: LoRa 915  */ {               0ULL,   915'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 19: Airband   */ {               0ULL,               0ULL,               0ULL,   127'500'000ULL,               0ULL },
        /* 20: MURS      */ {               0ULL,               0ULL,               0ULL,               0ULL,   153'210'000ULL },
        /* 21: Marine    */ {               0ULL,               0ULL,               0ULL,               0ULL,   159'012'500ULL },
        /* 22: GMRS/FRS  */ {               0ULL,               0ULL,               0ULL,               0ULL,   465'137'500ULL },
        /* 23: CB        */ {               0ULL,               0ULL,    27'385'000ULL,    27'185'000ULL,               0ULL },
        /* 24: ADS-B 978 */ {               0ULL,   978'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 25: ADS-B 1090*/ {               0ULL, 1'090'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 26: 2.4G ISM  */ {               0ULL, 2'442'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 27: 5.8G ISM  */ {               0ULL, 5'800'000'000ULL,               0ULL,               0ULL,               0ULL },
    },
    { // Region 3 (Asia-Pacific)
        /* 0: 160m       */ {     1'815'000ULL,     1'835'000ULL,     1'920'000ULL,     1'855'000ULL,               0ULL },
        /* 1: 80m        */ {     3'517'500ULL,     3'573'000ULL,     3'750'000ULL,               0ULL,               0ULL },
        /* 2: 60m        */ {     5'360'500ULL,     5'360'500ULL,     5'359'000ULL,               0ULL,               0ULL },
        /* 3: 40m        */ {     7'015'000ULL,     7'074'000ULL,     7'130'000ULL,               0ULL,               0ULL },
        /* 4: 30m        */ {    10'120'000ULL,    10'140'000ULL,               0ULL,               0ULL,               0ULL },
        /* 5: 20m        */ {    14'035'000ULL,    14'090'000ULL,    14'231'000ULL,    14'286'000ULL,               0ULL },
        /* 6: 17m        */ {    18'084'000ULL,    18'105'000ULL,    18'139'000ULL,               0ULL,               0ULL },
        /* 7: 15m        */ {    21'035'000ULL,    21'090'000ULL,    21'300'500ULL,               0ULL,               0ULL },
        /* 8: 12m        */ {    24'905'000ULL,    24'925'000ULL,    24'960'000ULL,               0ULL,               0ULL },
        /* 9: 10m        */ {    28'035'000ULL,    28'110'000ULL,    28'660'000ULL,    29'100'000ULL,    29'600'000ULL },
        /* 10: 6m        */ {    50'050'000ULL,    50'300'000ULL,    50'200'000ULL,               0ULL,    52'525'000ULL },
        /* 11: 2m        */ {   144'050'000ULL,   144'900'000ULL,   144'200'000ULL,               0ULL,   146'520'000ULL },
        /* 12: 1.25m     */ {   222'075'000ULL,   223'580'000ULL,   222'100'000ULL,               0ULL,   223'500'000ULL },
        /* 13: 70cm      */ {   432'085'000ULL,               0ULL,   432'100'000ULL,               0ULL,   433'500'000ULL },
        /* 14: 33cm      */ {   902'100'000ULL,               0ULL,   902'100'000ULL,               0ULL,   927'500'000ULL },
        /* 15: 23cm      */ { 1'296'100'000ULL,               0ULL, 1'296'100'000ULL,               0ULL, 1'294'500'000ULL },
        /* 16: LoRa 433  */ {               0ULL,   433'920'000ULL,               0ULL,               0ULL,               0ULL },
        /* 17: LoRa 868  */ {               0ULL,   866'500'000ULL,               0ULL,               0ULL,               0ULL },
        /* 18: LoRa 915  */ {               0ULL,   915'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 19: Airband   */ {               0ULL,               0ULL,               0ULL,   127'500'000ULL,               0ULL },
        /* 20: MURS      */ {               0ULL,               0ULL,               0ULL,               0ULL,   153'210'000ULL },
        /* 21: Marine    */ {               0ULL,               0ULL,               0ULL,               0ULL,   159'012'500ULL },
        /* 22: GMRS/FRS  */ {               0ULL,               0ULL,               0ULL,               0ULL,   465'137'500ULL },
        /* 23: CB        */ {               0ULL,               0ULL,    27'385'000ULL,    27'185'000ULL,               0ULL },
        /* 24: ADS-B 978 */ {               0ULL,   978'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 25: ADS-B 1090*/ {               0ULL, 1'090'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 26: 2.4G ISM  */ {               0ULL, 2'442'000'000ULL,               0ULL,               0ULL,               0ULL },
        /* 27: 5.8G ISM  */ {               0ULL, 5'800'000'000ULL,               0ULL,               0ULL,               0ULL },
    },
};

int regionTableIndex(int ituRegion) {
    if (ituRegion == 1) return 0;
    if (ituRegion == 3) return 2;
    return 1;
}

double wrapAngle(double a) {
    while (a > kPi) a -= 2.0 * kPi;
    while (a < -kPi) a += 2.0 * kPi;
    return a;
}

double oneWayLossAtFreq(const QVector<uint64_t> &freqsHz,
                        const QVector<std::complex<double>> &gammas,
                        uint64_t f) {
    const int n = static_cast<int>(freqsHz.size());
    if (n == 0 || gammas.size() != freqsHz.size()) return 0.0;
    auto it = std::lower_bound(freqsHz.begin(), freqsHz.end(), f);
    int idx = static_cast<int>(it - freqsHz.begin());
    if (idx >= n) idx = n - 1;
    else if (idx > 0 && (f - freqsHz[idx - 1]) < (freqsHz[idx] - f)) --idx;

    double magSum = 0.0;
    int count = 0;
    for (int j = idx - 2; j <= idx + 2; ++j) {
        if (j >= 0 && j < n) {
            magSum += std::abs(gammas[j]);
            ++count;
        }
    }
    const double avgMag = std::clamp(count > 0 ? magSum / count : 1.0, 1e-4, 1.0);
    return -10.0 * std::log10(avgMag); // Half of -20*log10(|G|)
}

} // namespace

const QVector<BandPreset> &bandPresets() {
    static const QVector<BandPreset> kBands = {
        {  0, QStringLiteral("160m"),       QStringLiteral("HF"),       1'800'000ULL,     2'000'000ULL },
        {  1, QStringLiteral("80m"),        QStringLiteral("HF"),       3'500'000ULL,     4'000'000ULL },
        {  2, QStringLiteral("60m"),        QStringLiteral("HF"),       5'330'500ULL,     5'406'500ULL },
        {  3, QStringLiteral("40m"),        QStringLiteral("HF"),       7'000'000ULL,     7'300'000ULL },
        {  4, QStringLiteral("30m"),        QStringLiteral("HF"),      10'100'000ULL,    10'150'000ULL },
        {  5, QStringLiteral("20m"),        QStringLiteral("HF"),      14'000'000ULL,    14'350'000ULL },
        {  6, QStringLiteral("17m"),        QStringLiteral("HF"),      18'068'000ULL,    18'168'000ULL },
        {  7, QStringLiteral("15m"),        QStringLiteral("HF"),      21'000'000ULL,    21'450'000ULL },
        {  8, QStringLiteral("12m"),        QStringLiteral("HF"),      24'890'000ULL,    24'990'000ULL },
        {  9, QStringLiteral("10m"),        QStringLiteral("HF"),      28'000'000ULL,    29'700'000ULL },
        { 10, QStringLiteral("6m"),         QStringLiteral("VHF/UHF"), 50'000'000ULL,    54'000'000ULL },
        { 11, QStringLiteral("2m"),         QStringLiteral("VHF/UHF"),144'000'000ULL,   148'000'000ULL },
        { 12, QStringLiteral("1.25m"),      QStringLiteral("VHF/UHF"),222'000'000ULL,   225'000'000ULL },
        { 13, QStringLiteral("70cm"),       QStringLiteral("VHF/UHF"),420'000'000ULL,   450'000'000ULL },
        { 14, QStringLiteral("33cm"),       QStringLiteral("VHF/UHF"),902'000'000ULL,   928'000'000ULL },
        { 15, QStringLiteral("23cm"),       QStringLiteral("VHF/UHF"),1'240'000'000ULL, 1'300'000'000ULL },
        { 16, QStringLiteral("LoRa 433"),   QStringLiteral("LoRa/ISM"),433'050'000ULL,  434'790'000ULL },
        { 17, QStringLiteral("LoRa 868"),   QStringLiteral("LoRa/ISM"),863'000'000ULL,  870'000'000ULL },
        { 18, QStringLiteral("LoRa 915"),   QStringLiteral("LoRa/ISM"),902'000'000ULL,  928'000'000ULL },
        { 19, QStringLiteral("Airband"),    QStringLiteral("Other"),  118'000'000ULL,   137'000'000ULL },
        { 20, QStringLiteral("MURS"),       QStringLiteral("Other"),  151'820'000ULL,   154'600'000ULL },
        { 21, QStringLiteral("Marine"),     QStringLiteral("Other"),  156'000'000ULL,   162'025'000ULL },
        { 22, QStringLiteral("GMRS/FRS"),   QStringLiteral("Other"),  462'550'000ULL,   467'725'000ULL },
        { 23, QStringLiteral("CB"),         QStringLiteral("Other"),   26'965'000ULL,    27'405'000ULL },
        { 24, QStringLiteral("ADS-B 978"),  QStringLiteral("Other"),  968'000'000ULL,   988'000'000ULL },
        { 25, QStringLiteral("ADS-B 1090"), QStringLiteral("Other"), 1'080'000'000ULL, 1'100'000'000ULL },
        { 26, QStringLiteral("2.4G ISM"),   QStringLiteral("SHF"),   2'400'000'000ULL, 2'483'500'000ULL },
        { 27, QStringLiteral("5.8G ISM"),   QStringLiteral("SHF"),   5'725'000'000ULL, 5'875'000'000ULL },
    };
    return kBands;
}

int bandCount() {
    return static_cast<int>(bandPresets().size());
}

uint64_t bandLoHz(int bandIndex, int ituRegion) {
    const auto &bands = bandPresets();
    if (bandIndex < 0 || bandIndex >= bands.size()) return 0;
    for (const auto &ov : kItuEdgeOverrides) {
        if (ov.band == bandIndex && ov.region == ituRegion) return ov.loHz;
    }
    return bands[bandIndex].loHz;
}

uint64_t bandHiHz(int bandIndex, int ituRegion) {
    const auto &bands = bandPresets();
    if (bandIndex < 0 || bandIndex >= bands.size()) return 0;
    for (const auto &ov : kItuEdgeOverrides) {
        if (ov.band == bandIndex && ov.region == ituRegion) return ov.hiHz;
    }
    return bands[bandIndex].hiHz;
}

uint64_t bandCenterHz(int bandIndex, int ituRegion) {
    const uint64_t lo = bandLoHz(bandIndex, ituRegion);
    const uint64_t hi = bandHiHz(bandIndex, ituRegion);
    return lo + (hi - lo) / 2;
}

uint64_t modeTargetHz(int bandIndex, int subMode, int ituRegion) {
    if (bandIndex < 0 || bandIndex >= bandCount()) return 0;
    if (subMode <= static_cast<int>(SubMode::Band) || subMode >= static_cast<int>(SubMode::Count)) {
        return bandCenterHz(bandIndex, ituRegion);
    }
    return kModeTargets[regionTableIndex(ituRegion)][bandIndex][subMode - 1];
}

QString subModeName(int subMode) {
    static const char *const kNames[] = { "BAND", "CW", "DIGITAL", "SSB", "AM", "FM" };
    if (subMode < 0 || subMode >= static_cast<int>(SubMode::Count)) return QStringLiteral("BAND");
    return QString::fromLatin1(kNames[subMode]);
}

int nextValidSubMode(int bandIndex, int currentSubMode, int ituRegion, int dir) {
    const int count = static_cast<int>(SubMode::Count);
    int m = currentSubMode;
    for (int i = 0; i < count; ++i) {
        m = (m + (dir >= 0 ? 1 : count - 1)) % count;
        if (modeTargetHz(bandIndex, m, ituRegion) != 0) return m;
    }
    return static_cast<int>(SubMode::Band);
}

SweepRange sweepRangeForBand(int bandIndex, int ituRegion) {
    const uint64_t lo = bandLoHz(bandIndex, ituRegion);
    const uint64_t hi = bandHiHz(bandIndex, ituRegion);
    const uint64_t margin = (hi > lo) ? (hi - lo) / 2 : 0;
    const uint64_t rawStart = (lo > margin) ? (lo - margin) : kMinFreqHz;
    const uint64_t rawStop = hi + margin;
    SweepRange r;
    r.startHz = std::clamp(rawStart, kMinFreqHz, kMaxFreqHz);
    r.stopHz = std::clamp(rawStop, kMinFreqHz, kMaxFreqHz);
    if (r.stopHz <= r.startHz) {
        r.stopHz = std::min<uint64_t>(kMaxFreqHz, r.startHz + 100'000ULL);
    }
    return r;
}

const QVector<CoaxPreset> &coaxPresets() {
    static const QVector<CoaxPreset> kCoax = {
        { 0, QStringLiteral("RG-58"),   0.66, false },
        { 1, QStringLiteral("RG-8X"),   0.78, false },
        { 2, QStringLiteral("RG-213"),  0.66, false },
        { 3, QStringLiteral("LMR-240"), 0.84, false },
        { 4, QStringLiteral("LMR-400"), 0.85, false },
        { 5, QStringLiteral("RG-174"),  0.66, false },
        { 6, QStringLiteral("RG-316"),  0.69, false },
        { 7, QStringLiteral("RG-6"),    0.85, false },
        { 8, QStringLiteral("RG-59"),   0.66, false },
        { 9, QStringLiteral("Custom"),  0.66, true  },
    };
    return kCoax;
}

std::complex<double> reReferenceGamma(std::complex<double> gamma50, double z0Ohms) {
    if (std::abs(z0Ohms - 50.0) < 1e-6 || z0Ohms <= 0.0) return gamma50;
    const std::complex<double> denom = 1.0 - gamma50;
    if (std::norm(denom) < 1e-12) return { 1.0, 0.0 };
    const std::complex<double> z = 50.0 * (1.0 + gamma50) / denom;
    const std::complex<double> zDen = z + z0Ohms;
    if (std::norm(zDen) < 1e-12) return { 1.0, 0.0 };
    return (z - z0Ohms) / zDen;
}

double gammaToSwr(std::complex<double> gamma) {
    const double mag = std::abs(gamma);
    if (!std::isfinite(mag) || mag >= 0.999) {
        return std::numeric_limits<double>::infinity();
    }
    return (1.0 + mag) / (1.0 - mag);
}

double gammaToReturnLossDb(std::complex<double> gamma) {
    const double mag = std::abs(gamma);
    if (!std::isfinite(mag) || mag <= 1e-6) return 120.0;
    if (mag >= 1.0) return 0.0;
    return -20.0 * std::log10(mag);
}

std::complex<double> gammaToImpedance(std::complex<double> gamma, double refZ0) {
    const std::complex<double> denom = 1.0 - gamma;
    if (std::norm(denom) < 1e-12) {
        return { 1e9, 0.0 };
    }
    return refZ0 * (1.0 + gamma) / denom;
}

int swrStars(double swr) {
    if (!std::isfinite(swr) || !(swr < 3.005)) return 0;
    if (swr < 1.205) return 5;
    if (swr < 1.505) return 4;
    if (swr < 2.005) return 3;
    if (swr < 2.505) return 2;
    return 1;
}

QString swrVerdict(double swr, bool isOpen, bool isFlat) {
    if (isOpen || !std::isfinite(swr)) return QStringLiteral("OPEN");
    if (isFlat) return QStringLiteral("FLAT");
    if (swr <= 1.505) return QStringLiteral("GOOD");
    if (swr <= 2.005) return QStringLiteral("OK");
    return QStringLiteral("HIGH");
}

QString formatFrequency(uint64_t hz) {
    if (hz >= 1'000'000'000ULL) {
        return QStringLiteral("%1 GHz").arg(static_cast<double>(hz) / 1e9, 0, 'f', 4);
    }
    if (hz >= 1'000'000ULL) {
        return QStringLiteral("%1 MHz").arg(static_cast<double>(hz) / 1e6, 0, 'f', 3);
    }
    if (hz >= 1'000ULL) {
        return QStringLiteral("%1 kHz").arg(static_cast<double>(hz) / 1e3, 0, 'f', 1);
    }
    return QStringLiteral("%1 Hz").arg(hz);
}

QString formatBandwidth(uint64_t hz, bool edgeOverflow) {
    const QString prefix = edgeOverflow ? QStringLiteral("> ") : QString();
    if (hz >= 1'000'000ULL) {
        return prefix + QStringLiteral("%1 MHz").arg(static_cast<double>(hz) / 1e6, 0, 'f', 2);
    }
    if (hz >= 1'000ULL) {
        return prefix + QStringLiteral("%1 kHz").arg(static_cast<double>(hz) / 1e3, 0, 'f', 0);
    }
    return prefix + QStringLiteral("%1 Hz").arg(hz);
}

QString formatSwr(double swr) {
    if (!std::isfinite(swr) || swr > 99.9) return QStringLiteral("OPEN");
    return QStringLiteral("%1:1").arg(swr, 0, 'f', 2);
}

QString formatImpedance(double r, double x) {
    if (!std::isfinite(r) || !std::isfinite(x) || std::abs(r) > 99999.0 || std::abs(x) > 99999.0) {
        return QStringLiteral("OPEN");
    }
    const QChar sign = (x < 0.0) ? QChar(u'-') : QChar(u'+');
    return QStringLiteral("%1 %2 j%3 \u03A9")
        .arg(r, 0, 'f', 1)
        .arg(sign)
        .arg(std::abs(x), 0, 'f', 1);
}

SweepAnalysis analyzeAntennaSweep(const QVector<uint64_t> &freqsHz,
                                  const QVector<std::complex<double>> &gammas50,
                                  uint64_t targetHz,
                                  double refZ0) {
    SweepAnalysis res;
    const int n = static_cast<int>(freqsHz.size());
    if (n < 2 || gammas50.size() != freqsHz.size()) {
        res.flags = FlagOpen;
        res.verdict = QStringLiteral("OPEN");
        res.trimHint = QStringLiteral("NO DATA");
        return res;
    }

    QVector<std::complex<double>> gammasRef(n);
    QVector<double> swrs(n);
    int imin = 0;
    double smin = std::numeric_limits<double>::infinity();
    double smax = 0.0;

    for (int i = 0; i < n; ++i) {
        gammasRef[i] = reReferenceGamma(gammas50[i], refZ0);
        const double s = gammaToSwr(gammasRef[i]);
        swrs[i] = s;
        if (s < smin) {
            smin = s;
            imin = i;
        }
        if (std::isfinite(s) && s > smax) {
            smax = s;
        }
    }

    res.flags = FlagValid;
    res.bestIndex = imin;
    res.bestSwr = smin;

    if (targetHz == 0) {
        targetHz = freqsHz.first() + (freqsHz.last() - freqsHz.first()) / 2;
    }
    res.targetFreqHz = targetHz;

    // Locate nearest point to target frequency
    auto itTarget = std::lower_bound(freqsHz.begin(), freqsHz.end(), targetHz);
    int ti = static_cast<int>(itTarget - freqsHz.begin());
    if (ti >= n) ti = n - 1;
    else if (ti > 0 && (targetHz - freqsHz[ti - 1]) < (freqsHz[ti] - targetHz)) --ti;

    res.targetSwr = swrs[ti];
    const auto zTarget = gammaToImpedance(gammasRef[ti], refZ0);
    res.targetR = zTarget.real();
    res.targetX = zTarget.imag();
    res.targetRlDb = gammaToReturnLossDb(gammasRef[ti]);

    if (!std::isfinite(smin) || smin > 50.0) {
        res.flags |= FlagOpen;
        res.bestFreqHz = freqsHz[imin];
        res.verdict = QStringLiteral("OPEN");
        res.stars = 0;
        res.trimHint = QStringLiteral("NO ANTENNA");
        res.trimDetail = QStringLiteral("Check feedline or connector");
        return res;
    }

    if (smax - smin < kFlatDelta) {
        res.flags |= FlagFlat;
    }

    const auto zBest = gammaToImpedance(gammasRef[imin], refZ0);
    res.bestR = zBest.real();
    res.bestX = zBest.imag();
    res.bestFreqHz = freqsHz[imin];

    if (imin == 0) {
        res.flags |= FlagDipBelow;
    } else if (imin == n - 1) {
        res.flags |= FlagDipAbove;
    } else {
        // Parabolic 3-point sub-sample interpolation around the dip
        const double y0 = swrs[imin - 1];
        const double y1 = swrs[imin];
        const double y2 = swrs[imin + 1];
        const double den = y0 - 2.0 * y1 + y2;
        if (std::isfinite(y0) && std::isfinite(y2) && den > 1e-12) {
            const double d = 0.5 * (y0 - y2) / den;
            if (d > -0.5 && d < 0.5) {
                const double step = static_cast<double>(freqsHz[imin + 1] - freqsHz[imin - 1]) * 0.5;
                const double interpHz = static_cast<double>(freqsHz[imin]) + d * step;
                if (interpHz > 0.0) {
                    res.bestFreqHz = static_cast<uint64_t>(std::llround(interpHz));
                }
            }
        }
    }

    // 2:1 SWR bandwidth around the dip with linear crossing interpolation
    auto crossFreq = [&](int inside, int outside) -> uint64_t {
        const double si = swrs[inside];
        const double sj = swrs[outside];
        double t = 0.0;
        if (std::isfinite(sj) && std::abs(sj - si) > 1e-12) {
            t = std::clamp((kSwrOk - si) / (sj - si), 0.0, 1.0);
        }
        const double f0 = static_cast<double>(freqsHz[inside]);
        const double f1 = static_cast<double>(freqsHz[outside]);
        return static_cast<uint64_t>(std::llround(f0 + t * (f1 - f0)));
    };

    if (smin <= kSwrOk) {
        int l = imin;
        int r = imin;
        res.flags |= FlagBwValid;
        while (l > 0 && swrs[l - 1] <= kSwrOk) --l;
        while (r < n - 1 && swrs[r + 1] <= kSwrOk) ++r;
        if (l == 0) {
            res.bwLoHz = freqsHz.first();
            res.flags |= FlagBwEdgeLo;
        } else {
            res.bwLoHz = crossFreq(l, l - 1);
        }
        if (r == n - 1) {
            res.bwHiHz = freqsHz.last();
            res.flags |= FlagBwEdgeHi;
        } else {
            res.bwHiHz = crossFreq(r, r + 1);
        }
        res.bwHz = (res.bwHiHz > res.bwLoHz) ? (res.bwHiHz - res.bwLoHz) : 0;
    }

    const bool isFlat = (res.flags & FlagFlat) != 0;
    res.verdict = swrVerdict(res.targetSwr, false, isFlat);
    res.stars = isFlat ? swrStars(res.bestSwr) : swrStars(res.bestSwr);

    // Trim hint
    if (isFlat) {
        res.trimHint = QStringLiteral("FLAT RESPONSE");
        res.trimDetail = QStringLiteral("Dummy load or high-loss feedline");
    } else if (res.flags & FlagDipBelow) {
        res.trimHint = QStringLiteral("SHORTEN");
        res.trimDetail = QStringLiteral("Dip is below the sweep range");
    } else if (res.flags & FlagDipAbove) {
        res.trimHint = QStringLiteral("LENGTHEN");
        res.trimDetail = QStringLiteral("Dip is above the sweep range");
    } else {
        const double ratio = static_cast<double>(res.bestFreqHz) / static_cast<double>(res.targetFreqHz);
        const double pct = std::abs(1.0 - ratio) * 100.0;
        if (pct < 0.3) {
            res.trimHint = QStringLiteral("ON TARGET");
            res.trimDetail = QStringLiteral("Resonant within 0.3% of target");
        } else if (ratio < 1.0) {
            const uint64_t diff = res.targetFreqHz - res.bestFreqHz;
            res.trimHint = QStringLiteral("SHORTEN %1%").arg(pct, 0, 'f', 1);
            res.trimDetail = QStringLiteral("Dip is %1 below target").arg(formatFrequency(diff));
        } else {
            const uint64_t diff = res.bestFreqHz - res.targetFreqHz;
            res.trimHint = QStringLiteral("LENGTHEN %1%").arg(pct, 0, 'f', 1);
            res.trimDetail = QStringLiteral("Dip is %1 above target").arg(formatFrequency(diff));
        }
    }

    return res;
}

bool SolCalibration::isValid() const {
    return rangeIndex >= 0
           && freqsHz.size() >= 2
           && e00.size() == freqsHz.size()
           && e11.size() == freqsHz.size()
           && deltaE.size() == freqsHz.size()
           && stopHz > startHz;
}

bool SolCalibration::covers(uint64_t loHz, uint64_t hiHz) const {
    return isValid() && startHz <= loHz && stopHz >= hiHz;
}

std::complex<double> SolCalibration::apply(uint64_t freqHz, std::complex<double> rawGamma) const {
    if (!isValid()) return rawGamma;

    std::complex<double> cE00;
    std::complex<double> cE11;
    std::complex<double> cDelta;

    if (freqHz <= freqsHz.first()) {
        cE00 = e00.first();
        cE11 = e11.first();
        cDelta = deltaE.first();
    } else if (freqHz >= freqsHz.last()) {
        cE00 = e00.last();
        cE11 = e11.last();
        cDelta = deltaE.last();
    } else {
        auto it = std::lower_bound(freqsHz.begin(), freqsHz.end(), freqHz);
        const int hi = static_cast<int>(it - freqsHz.begin());
        const int lo = std::max(0, hi - 1);
        if (hi == lo || freqsHz[hi] == freqsHz[lo]) {
            cE00 = e00[lo];
            cE11 = e11[lo];
            cDelta = deltaE[lo];
        } else {
            const double t = static_cast<double>(freqHz - freqsHz[lo])
                             / static_cast<double>(freqsHz[hi] - freqsHz[lo]);
            cE00 = e00[lo] * (1.0 - t) + e00[hi] * t;
            cE11 = e11[lo] * (1.0 - t) + e11[hi] * t;
            cDelta = deltaE[lo] * (1.0 - t) + deltaE[hi] * t;
        }
    }

    const std::complex<double> num = rawGamma - cE00;
    const std::complex<double> den = cE11 * num + cDelta;
    if (std::norm(den) < 1e-12) return rawGamma;
    return num / den;
}

SolCalibration computeSolCalibration(int rangeIndex,
                                     const QString &rangeName,
                                     const QVector<uint64_t> &freqsHz,
                                     const QVector<std::complex<double>> &measOpen,
                                     const QVector<std::complex<double>> &measShort,
                                     const QVector<std::complex<double>> &measLoad,
                                     const QString &timestamp) {
    SolCalibration cal;
    const int n = static_cast<int>(freqsHz.size());
    if (n < 2 || measOpen.size() != n || measShort.size() != n || measLoad.size() != n) {
        return cal;
    }

    cal.rangeIndex = rangeIndex;
    cal.name = rangeName;
    cal.startHz = freqsHz.first();
    cal.stopHz = freqsHz.last();
    cal.timestamp = timestamp.isEmpty()
                        ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
                        : timestamp;
    cal.freqsHz = freqsHz;
    cal.e00.resize(n);
    cal.e11.resize(n);
    cal.deltaE.resize(n);

    for (int i = 0; i < n; ++i) {
        const auto &go = measOpen[i];
        const auto &gs = measShort[i];
        const auto &gl = measLoad[i];

        const std::complex<double> e00 = gl;
        const std::complex<double> diffOs = go - gs;
        std::complex<double> e11{ 0.0, 0.0 };
        if (std::norm(diffOs) > 1e-12) {
            e11 = (go + gs - 2.0 * e00) / diffOs;
        }
        const std::complex<double> delta = (go - e00) * (1.0 - e11);

        cal.e00[i] = e00;
        cal.e11[i] = e11;
        cal.deltaE[i] = delta;
    }
    return cal;
}

CalCheckResult checkOpenStandard(const QVector<std::complex<double>> &measOpen) {
    CalCheckResult r;
    if (measOpen.isEmpty()) {
        r.ok = false;
        r.warning = QStringLiteral("No data received for OPEN standard.");
        return r;
    }
    double avgMag = 0.0;
    for (const auto &g : measOpen) avgMag += std::abs(g);
    avgMag /= static_cast<double>(measOpen.size());
    if (avgMag < 0.35) {
        r.ok = false;
        r.warning = QStringLiteral("Reading looks like a 50 \u03A9 LOAD (|\u0393|=%1). Attach OPEN standard.")
                        .arg(avgMag, 0, 'f', 2);
    }
    return r;
}

CalCheckResult checkShortStandard(const QVector<std::complex<double>> &measShort,
                                  const QVector<std::complex<double>> &measOpen) {
    CalCheckResult r;
    if (measShort.isEmpty()) {
        r.ok = false;
        r.warning = QStringLiteral("No data received for SHORT standard.");
        return r;
    }
    double avgMag = 0.0;
    for (const auto &g : measShort) avgMag += std::abs(g);
    avgMag /= static_cast<double>(measShort.size());
    if (avgMag < 0.35) {
        r.ok = false;
        r.warning = QStringLiteral("Reading looks like a 50 \u03A9 LOAD (|\u0393|=%1). Attach SHORT standard.")
                        .arg(avgMag, 0, 'f', 2);
        return r;
    }
    if (measOpen.size() == measShort.size()) {
        double avgSep = 0.0;
        for (int i = 0; i < measShort.size(); ++i) {
            avgSep += std::abs(measOpen[i] - measShort[i]);
        }
        avgSep /= static_cast<double>(measShort.size());
        if (avgSep < 0.5) {
            r.ok = false;
            r.warning = QStringLiteral("SHORT is too close to OPEN (|\u0393o-\u0393s|=%1). Attach SHORT standard.")
                            .arg(avgSep, 0, 'f', 2);
        }
    }
    return r;
}

CalCheckResult checkLoadStandard(const QVector<std::complex<double>> &measLoad,
                                 const QVector<std::complex<double>> &measOpen,
                                 const QVector<std::complex<double>> &measShort) {
    CalCheckResult r;
    if (measLoad.isEmpty()) {
        r.ok = false;
        r.warning = QStringLiteral("No data received for LOAD standard.");
        return r;
    }
    double avgMag = 0.0;
    for (const auto &g : measLoad) avgMag += std::abs(g);
    avgMag /= static_cast<double>(measLoad.size());
    if (avgMag > 0.35) {
        r.ok = false;
        r.warning = QStringLiteral("High reflection on LOAD (|\u0393|=%1). Attach 50 \u03A9 LOAD standard.")
                        .arg(avgMag, 0, 'f', 2);
        return r;
    }
    if (measOpen.size() == measLoad.size()) {
        double sepO = 0.0;
        for (int i = 0; i < measLoad.size(); ++i) sepO += std::abs(measLoad[i] - measOpen[i]);
        sepO /= static_cast<double>(measLoad.size());
        if (sepO < 0.25) {
            r.ok = false;
            r.warning = QStringLiteral("LOAD matches OPEN. Attach 50 \u03A9 LOAD standard.");
            return r;
        }
    }
    if (measShort.size() == measLoad.size()) {
        double sepS = 0.0;
        for (int i = 0; i < measLoad.size(); ++i) sepS += std::abs(measLoad[i] - measShort[i]);
        sepS /= static_cast<double>(measLoad.size());
        if (sepS < 0.25) {
            r.ok = false;
            r.warning = QStringLiteral("LOAD matches SHORT. Attach 50 \u03A9 LOAD standard.");
            return r;
        }
    }
    return r;
}

CableCheckResult analyzeCableCheck(const QVector<uint64_t> &freqsHz,
                                   const QVector<std::complex<double>> &gammas50,
                                   double vf) {
    CableCheckResult res;
    const int n = static_cast<int>(freqsHz.size());
    if (n < 8 || gammas50.size() != freqsHz.size()) {
        res.warning = QStringLiteral("Insufficient sweep points for cable check.");
        return res;
    }

    double prev = 0.0;
    double unw = 0.0;
    double sx = 0.0;
    double sy = 0.0;
    double sxx = 0.0;
    double sxy = 0.0;
    double magSum = 0.0;
    double maxStep = 0.0;

    for (int i = 0; i < n; ++i) {
        const auto &g = gammas50[i];
        const double ph = std::atan2(g.imag(), g.real());
        if (i > 0) {
            const double d = wrapAngle(ph - prev);
            maxStep = std::max(maxStep, std::abs(d));
            unw += d;
        } else {
            unw = ph;
        }
        prev = ph;
        const double xMHz = static_cast<double>(freqsHz[i]) * 1e-6;
        sx += xMHz;
        sy += unw;
        sxx += xMHz * xMHz;
        sxy += xMHz * unw;
        magSum += std::abs(g);
    }

    const double avgMag = magSum / static_cast<double>(n);
    const double den = static_cast<double>(n) * sxx - sx * sx;
    if (den <= 1e-12) {
        res.warning = QStringLiteral("Invalid frequency span for cable check.");
        return res;
    }

    const double slope = (static_cast<double>(n) * sxy - sx * sy) / den; // rad per MHz
    const double icpt = (sy - slope * sx) / static_cast<double>(n);      // phase at 0 Hz

    res.valid = true;
    res.isLoaded = avgMag < 0.3;
    res.isAliased = maxStep > 0.75 * kPi;
    const double e = wrapAngle(icpt);
    res.isShort = (e > kPi / 2.0 || e < -kPi / 2.0);
    res.delaySec = std::max(0.0, -slope / (2.0 * kPi) * 1e-6);
    const double clampedVf = std::clamp(vf, 0.1, 1.0);
    res.lengthM = kSpeedOfLight * clampedVf * res.delaySec * 0.5;
    res.lengthFt = res.lengthM * 3.280839895;

    if (res.isLoaded) {
        res.endState = QStringLiteral("LOADED / TERMINATED");
        res.warning = QStringLiteral("Far end appears terminated or very lossy. Disconnect antenna for cable length.");
    } else if (res.isAliased) {
        res.endState = res.isShort ? QStringLiteral("SHORT (ALIASED)") : QStringLiteral("OPEN (ALIASED)");
        res.warning = QStringLiteral("Cable is too long for this sweep step; length may be aliased.");
    } else if (res.isShort) {
        res.endState = QStringLiteral("SHORTED");
    } else {
        res.endState = QStringLiteral("OPEN");
    }

    struct ProbeBand {
        const char *name;
        uint64_t freqHz;
    };
    static constexpr ProbeBand kProbeBands[] = {
        { "80m",  3'600'000ULL },
        { "40m",  7'100'000ULL },
        { "20m", 14'200'000ULL },
        { "10m", 28'500'000ULL },
        { "6m",  51'000'000ULL },
        { "2m", 146'000'000ULL },
        { "70cm", 440'000'000ULL },
    };

    const uint64_t fMin = freqsHz.first();
    const uint64_t fMax = freqsHz.last();
    for (const auto &pb : kProbeBands) {
        if (pb.freqHz >= fMin && pb.freqHz <= fMax) {
            CableBandLoss bl;
            bl.band = QString::fromLatin1(pb.name);
            bl.freqMHz = static_cast<double>(pb.freqHz) / 1e6;
            bl.lossDb = oneWayLossAtFreq(freqsHz, gammas50, pb.freqHz);
            bl.highLoss = bl.lossDb >= 3.0;
            res.losses.push_back(bl);
        }
    }

    return res;
}

CoaxTestResult analyzeCoaxTest(const QVector<uint64_t> &freqsHz,
                               const QVector<std::complex<double>> &openGammas50,
                               const QVector<std::complex<double>> &shortGammas50,
                               double knownLengthM) {
    CoaxTestResult res;
    const int n = static_cast<int>(freqsHz.size());
    if (n < 8 || openGammas50.size() != n || shortGammas50.size() != n) {
        res.status = QStringLiteral("Insufficient sweep data.");
        return res;
    }

    const auto openCheck = analyzeCableCheck(freqsHz, openGammas50, 0.66);
    const auto shortCheck = analyzeCableCheck(freqsHz, shortGammas50, 0.66);
    if (!openCheck.valid || openCheck.isLoaded) {
        res.status = QStringLiteral("OPEN sweep looks loaded or invalid.");
        return res;
    }
    if (!shortCheck.valid || shortCheck.isLoaded || !shortCheck.isShort) {
        res.status = QStringLiteral("SHORT sweep did not read as a short circuit.");
        return res;
    }

    double sumZ0 = 0.0;
    int validPoints = 0;
    for (int i = 0; i < n; ++i) {
        const auto zo = gammaToImpedance(openGammas50[i], 50.0);
        const auto zs = gammaToImpedance(shortGammas50[i], 50.0);
        const double mo = std::abs(zo);
        const double ms = std::abs(zs);
        if (!std::isfinite(mo) || !std::isfinite(ms)) continue;
        if (mo < 1e-3 || ms < 0.1 * mo || ms > 10.0 * mo) continue;
        sumZ0 += std::sqrt(mo * ms);
        ++validPoints;
    }

    res.delaySec = 0.5 * (openCheck.delaySec + shortCheck.delaySec);
    if (validPoints >= 5) {
        res.z0Ohms = sumZ0 / static_cast<double>(validPoints);
        res.valid = true;
    } else {
        res.status = QStringLiteral("Not enough valid points to compute Z0.");
        return res;
    }

    if (knownLengthM > 0.05 && res.delaySec > 1e-11) {
        const double vf = (2.0 * knownLengthM) / (kSpeedOfLight * res.delaySec);
        if (vf >= 0.1 && vf <= 1.05) {
            res.vf = vf;
        }
    }

    res.status = (res.vf > 0.0)
                     ? QStringLiteral("Measured Z0 and velocity factor")
                     : QStringLiteral("Measured Z0 (enter known length for VF)");
    return res;
}

} // namespace rf
