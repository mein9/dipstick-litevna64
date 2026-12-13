#include "vna_protocol.h"

#include "rf_analyzer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

QString readTrimmedFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromLatin1(f.readAll()).trimmed().toLower();
}

void appendLe16(std::vector<uint8_t> &buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

void appendLe64(std::vector<uint8_t> &buf, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFFu));
    }
}

int32_t readLeI32(const uint8_t *p) {
    const uint32_t u = static_cast<uint32_t>(p[0])
                       | (static_cast<uint32_t>(p[1]) << 8)
                       | (static_cast<uint32_t>(p[2]) << 16)
                       | (static_cast<uint32_t>(p[3]) << 24);
    int32_t s = 0;
    std::memcpy(&s, &u, sizeof(s));
    return s;
}

uint16_t readLeU16(const uint8_t *p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0])
                                 | (static_cast<uint16_t>(p[1]) << 8));
}

// Fast deterministic PRNG for reproducible low-level RF noise in simulator mode
double pseudoGaussian(uint64_t key, uint32_t seed) {
    uint64_t x = key ^ (static_cast<uint64_t>(seed) * 0x9E3779B97F4A7C15ULL + 0xBF58476D1CE4E5B9ULL);
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBULL;
    x ^= x >> 31;
    const double u1 = static_cast<double>(x & 0xFFFFFFULL) / static_cast<double>(0x1000000ULL);
    const double u2 = static_cast<double>((x >> 24) & 0xFFFFFFULL) / static_cast<double>(0x1000000ULL);
    const double u3 = static_cast<double>((x >> 48) & 0xFFFFULL) / static_cast<double>(0x10000ULL);
    return (u1 + u2 + u3 - 1.5); // Approx zero-mean, std ~ 0.5
}

struct SimResonance {
    double freqHz;
    double q;
    double minSwr;
    double feedDelayNs;
};

constexpr SimResonance kSimResonances[] = {
    {     1'880'000.0, 26.0, 1.42,  6.0 }, // 160m
    {     3'720'000.0, 28.0, 1.38,  8.0 }, // 80m
    {     5'365'000.0, 34.0, 1.30,  7.0 }, // 60m
    {     7'160'000.0, 30.0, 1.35,  9.0 }, // 40m
    {    10'125'000.0, 38.0, 1.28,  7.0 }, // 30m
    {    14'120'000.0, 34.0, 1.18, 10.0 }, // 20m
    {    18'110'000.0, 40.0, 1.26,  8.0 }, // 17m
    {    21'220'000.0, 34.0, 1.24,  9.0 }, // 15m
    {    24'940'000.0, 42.0, 1.30,  7.0 }, // 12m
    {    28'450'000.0, 28.0, 1.25, 11.0 }, // 10m
    {    51'400'000.0, 24.0, 1.22,  6.0 }, // 6m
    {   146'300'000.0, 30.0, 1.15,  4.0 }, // 2m
    {   223'400'000.0, 30.0, 1.26,  3.5 }, // 1.25m
    {   433'900'000.0, 42.0, 1.22,  2.5 }, // LoRa 433
    {   445'500'000.0, 28.0, 1.28,  2.5 }, // 70cm
    {   867'500'000.0, 32.0, 1.25,  1.8 }, // LoRa 868
    {   912'000'000.0, 26.0, 1.30,  1.6 }, // 33cm / LoRa 915
    {   977'500'000.0, 32.0, 1.24,  1.5 }, // ADS-B 978
    { 1'089'000'000.0, 34.0, 1.20,  1.4 }, // ADS-B 1090
    { 1'272'000'000.0, 26.0, 1.32,  1.2 }, // 23cm
    { 2'440'000'000.0, 22.0, 1.22,  0.8 }, // 2.4G ISM
    { 5'790'000'000.0, 20.0, 1.32,  0.4 }, // 5.8G ISM
};

std::complex<double> simulateAntennaGamma(double freqHz, double sweepCenterHz) {
    // Pick the nearest resonance to the sweep center; if none is within 12%, synthesize a fallback dip.
    const SimResonance *chosen = nullptr;
    double bestRel = 0.12;
    for (const auto &r : kSimResonances) {
        const double rel = std::abs(r.freqHz - sweepCenterHz) / std::max(1.0, sweepCenterHz);
        if (rel < bestRel) {
            bestRel = rel;
            chosen = &r;
        }
    }

    const double f0 = chosen ? chosen->freqHz : sweepCenterHz * 0.994;
    const double q = chosen ? chosen->q : 28.0;
    const double minSwr = chosen ? chosen->minSwr : 1.32;
    const double delaySec = (chosen ? chosen->feedDelayNs : 3.0) * 1e-9;

    const double rAtDip = 50.0 * minSwr;
    const double detune = (freqHz / f0) - (f0 / freqHz);
    const std::complex<double> zAnt(rAtDip, q * rAtDip * detune);
    const std::complex<double> gAnt = (zAnt - 50.0) / (zAnt + 50.0);

    // Slight feedline electrical rotation
    const double phase = -4.0 * kPi * freqHz * delaySec;
    return gAnt * std::polar(1.0, phase);
}

std::complex<double> simulateCoaxGamma(double freqHz, bool isShort) {
    // 12.4 m RG-58 coax: VF = 0.66, Z0 = 50.8 ohm, realistic skin-effect loss
    constexpr double kLenM = 12.4;
    constexpr double kVf = 0.66;
    constexpr double kZ0 = 50.8;

    const double fMHz = std::max(0.05, freqHz * 1e-6);
    const double alphaDbPerM = 0.017 * std::sqrt(fMHz) + 0.0002 * fMHz;
    const double alphaNp = (alphaDbPerM * kLenM) / 8.685889638;
    const double betaL = (2.0 * kPi * freqHz * kLenM) / (rf::kSpeedOfLight * kVf);

    const std::complex<double> gammaL(alphaNp, betaL);
    const std::complex<double> tanhGl = std::tanh(gammaL);

    std::complex<double> zin;
    if (isShort) {
        zin = kZ0 * tanhGl;
    } else {
        if (std::norm(tanhGl) < 1e-12) {
            zin = { 1e9, 0.0 };
        } else {
            zin = kZ0 / tanhGl;
        }
    }
    return (zin - 50.0) / (zin + 50.0);
}

} // namespace

QString VnaDeviceInfo::label() const {
    QString hwStr;
    if (hwRev >= 0x10 && (hwRev >> 4) <= 9 && (hwRev & 0x0F) <= 9) {
        hwStr = QStringLiteral("%1.%2").arg(hwRev >> 4).arg(hwRev & 0x0F);
    } else {
        hwStr = QString::number(hwRev);
    }
    return QStringLiteral("LiteVNA 64 (HW %1 / FW %2.%3)")
        .arg(hwStr)
        .arg(fwMajor)
        .arg(fwMinor);
}

VnaProtocol::VnaProtocol(std::shared_ptr<std::atomic<bool>> cancelFlag)
    : m_cancel(std::move(cancelFlag)) {}

VnaProtocol::~VnaProtocol() {
    disconnectDevice();
}

bool VnaProtocol::isSafeRegister(uint8_t addr) {
    // NEVER send any opcode or register address in 0xE0..0xEF (DFU / flash / reboot).
    return addr < 0xE0 || addr > 0xEF;
}

QString VnaProtocol::discoverPort() {
    QDir ttyDir(QStringLiteral("/sys/class/tty"));
    const QStringList entries = ttyDir.entryList({ QStringLiteral("ttyACM*") }, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &entry : entries) {
        const QString devPath = QStringLiteral("/dev/%1").arg(entry);
        const QString base = QStringLiteral("/sys/class/tty/%1/device").arg(entry);
        const QString candidates[] = {
            base + QStringLiteral("/.."),
            base + QStringLiteral("/../.."),
            base
        };
        for (const QString &dir : candidates) {
            const QString vid = readTrimmedFile(dir + QStringLiteral("/idVendor"));
            const QString pid = readTrimmedFile(dir + QStringLiteral("/idProduct"));
            if (vid == QStringLiteral("04b4") && pid == QStringLiteral("0008")) {
                if (::access(devPath.toLocal8Bit().constData(), R_OK | W_OK) == 0) {
                    return devPath;
                }
            }
        }
    }

    // Fallback: /dev/ttyACM0 if accessible
    if (::access("/dev/ttyACM0", R_OK | W_OK) == 0) {
        return QStringLiteral("/dev/ttyACM0");
    }
    return {};
}

int VnaProtocol::batteryPercentFromMv(int mv) {
    if (mv <= 0) return 0;
    const double pct = (static_cast<double>(mv) - 3300.0) / (4200.0 - 3300.0) * 100.0;
    return static_cast<int>(std::lround(std::clamp(pct, 0.0, 100.0)));
}

uint8_t VnaProtocol::computePacketChecksum(const uint8_t pkt[31]) {
    uint8_t c = 0x46;
    for (int i = 0; i < 31; ++i) {
        c = static_cast<uint8_t>((c ^ (((c << 1) & 0xFFu) | 1u)) ^ pkt[i]);
    }
    return c;
}

bool VnaProtocol::parseFifoPacket(const uint8_t pkt[32],
                                  uint16_t &freqIndexOut,
                                  std::complex<double> &gammaOut) {
    if (computePacketChecksum(pkt) != pkt[31]) {
        return false;
    }
    const int32_t fwd0R = readLeI32(pkt + 0);
    const int32_t fwd0I = readLeI32(pkt + 4);
    const int32_t rev0R = readLeI32(pkt + 8);
    const int32_t rev0I = readLeI32(pkt + 12);
    freqIndexOut = readLeU16(pkt + 24);

    const std::complex<double> fwd(static_cast<double>(fwd0R), static_cast<double>(fwd0I));
    const std::complex<double> rev(static_cast<double>(rev0R), static_cast<double>(rev0I));
    if (std::norm(fwd) < 1e-12) {
        gammaOut = { 0.0, 0.0 };
    } else {
        gammaOut = rev / fwd;
    }
    return true;
}

bool VnaProtocol::writeAll(const uint8_t *data, size_t len, int timeoutMs) {
    if (m_fd < 0) return false;
    size_t sent = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    while (sent < len) {
        if (isCancelled()) return false;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return false;
        const int remMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        struct pollfd pfd{};
        pfd.fd = m_fd;
        pfd.events = POLLOUT;
        const int rc = ::poll(&pfd, 1, std::min(remMs, 50));
        if (rc < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (rc == 0) continue;
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) return false;

        const ssize_t n = ::write(m_fd, data + sent, len - sent);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

bool VnaProtocol::readExact(uint8_t *buf, size_t len, int timeoutMs) {
    if (m_fd < 0) return false;
    size_t got = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    while (got < len) {
        if (isCancelled()) return false;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return false;
        const int remMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());

        struct pollfd pfd{};
        pfd.fd = m_fd;
        pfd.events = POLLIN;
        const int rc = ::poll(&pfd, 1, std::min(remMs, 50));
        if (rc < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (rc == 0) continue;
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) return false;

        const ssize_t n = ::read(m_fd, buf + got, len - got);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            return false;
        }
        if (n == 0) continue;
        got += static_cast<size_t>(n);
    }
    return true;
}

bool VnaProtocol::resync() {
    static constexpr uint8_t kZeros[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    if (!writeAll(kZeros, sizeof(kZeros), 500)) return false;
    ::tcdrain(m_fd);
    ::tcflush(m_fd, TCIFLUSH);
    return true;
}

bool VnaProtocol::readReg1(uint8_t addr, uint8_t &valOut) {
    if (!isSafeRegister(addr)) return false;
    const uint8_t cmd[2] = { 0x10, addr };
    if (!writeAll(cmd, sizeof(cmd), 500)) return false;
    return readExact(&valOut, 1, 500);
}

bool VnaProtocol::readReg2(uint8_t addr, uint16_t &valOut) {
    if (!isSafeRegister(addr)) return false;
    const uint8_t cmd[2] = { 0x11, addr };
    if (!writeAll(cmd, sizeof(cmd), 500)) return false;
    uint8_t raw[2] = { 0, 0 };
    if (!readExact(raw, sizeof(raw), 500)) return false;
    valOut = readLeU16(raw);
    return true;
}

bool VnaProtocol::connectDevice(const QString &portPath, QString *errorOut) {
    disconnectDevice();

    const QString path = portPath.isEmpty() ? discoverPort() : portPath;
    if (path.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No LiteVNA 64 detected on /dev/ttyACM*");
        return false;
    }

    const int fd = ::open(path.toLocal8Bit().constData(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        if (errorOut) {
            *errorOut = QStringLiteral("Could not open %1: %2")
                            .arg(path, QString::fromLocal8Bit(std::strerror(errno)));
        }
        return false;
    }

    const int fl = ::fcntl(fd, F_GETFL, 0);
    if (fl >= 0) {
        ::fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
    }

    struct termios tio{};
    if (::tcgetattr(fd, &tio) != 0) {
        ::close(fd);
        if (errorOut) *errorOut = QStringLiteral("tcgetattr failed on %1").arg(path);
        return false;
    }
    ::cfmakeraw(&tio);
    tio.c_cflag |= (CLOCAL | CREAD);
    ::cfsetispeed(&tio, B115200);
    ::cfsetospeed(&tio, B115200);
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 1;
    if (::tcsetattr(fd, TCSANOW, &tio) != 0) {
        ::close(fd);
        if (errorOut) *errorOut = QStringLiteral("tcsetattr failed on %1").arg(path);
        return false;
    }

    m_fd = fd;
    m_info = VnaDeviceInfo{};
    m_info.portPath = path;

    if (!resync()) {
        disconnectDevice();
        if (errorOut) *errorOut = QStringLiteral("Failed to resync LiteVNA on %1").arg(path);
        return false;
    }

    // INDICATE (0x0D) -> expect 0x32 ('2')
    const uint8_t indicate = 0x0D;
    uint8_t reply = 0;
    if (!writeAll(&indicate, 1, 500) || !readExact(&reply, 1, 500) || reply != 0x32) {
        disconnectDevice();
        if (errorOut) {
            *errorOut = QStringLiteral("LiteVNA handshake failed on %1 (reply 0x%2)")
                            .arg(path)
                            .arg(reply, 2, 16, QLatin1Char('0'));
        }
        return false;
    }

    readReg1(0xF0, m_info.variant);
    readReg1(0xF1, m_info.protocol);
    readReg1(0xF2, m_info.hwRev);
    readReg1(0xF3, m_info.fwMajor);
    readReg1(0xF4, m_info.fwMinor);

    uint16_t vbat = 0;
    if (readReg2(0x5C, vbat)) {
        m_info.batteryMv = static_cast<int>(vbat);
        m_info.batteryPct = batteryPercentFromMv(m_info.batteryMv);
    }

    return true;
}

void VnaProtocol::leaveUsbMode() {
    if (m_fd < 0) return;
    static constexpr uint8_t kExitCmd[] = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x20, 0x26, 0x02
    };
    // Write directly even if cancel flag is set so hardware always exits USB mode cleanly.
    size_t sent = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
    while (sent < sizeof(kExitCmd) && std::chrono::steady_clock::now() < deadline) {
        const ssize_t n = ::write(m_fd, kExitCmd + sent, sizeof(kExitCmd) - sent);
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
    ::tcdrain(m_fd);
}

void VnaProtocol::disconnectDevice() {
    if (m_fd >= 0) {
        leaveUsbMode();
        ::close(m_fd);
        m_fd = -1;
    }
    m_info = VnaDeviceInfo{};
}

bool VnaProtocol::refreshBattery(int &mvOut, int &pctOut) {
    if (m_fd < 0) return false;
    uint16_t vbat = 0;
    if (!readReg2(0x5C, vbat)) return false;
    m_info.batteryMv = static_cast<int>(vbat);
    m_info.batteryPct = batteryPercentFromMv(m_info.batteryMv);
    mvOut = m_info.batteryMv;
    pctOut = m_info.batteryPct;
    return true;
}

bool VnaProtocol::sweepHardware(uint64_t startHz,
                                uint64_t stopHz,
                                int points,
                                uint8_t avg,
                                VnaSweepData &out,
                                QString *errorOut) {
    if (m_fd < 0) {
        if (errorOut) *errorOut = QStringLiteral("VNA not connected");
        return false;
    }

    points = std::clamp(points, 2, 1001);
    startHz = std::clamp(startHz, rf::kMinFreqHz, rf::kMaxFreqHz);
    stopHz = std::clamp(stopHz, startHz, rf::kMaxFreqHz);
    if (avg < 1) avg = 1;

    const uint64_t stepHz = (points > 1 && stopHz > startHz)
                                ? (stopHz - startHz) / static_cast<uint64_t>(points - 1)
                                : 0ULL;

    // 1. Setup command sequence (never uses 0xE0..0xEF)
    std::vector<uint8_t> cmd;
    cmd.reserve(64);
    for (int i = 0; i < 8; ++i) cmd.push_back(0x00); // Resync
    cmd.insert(cmd.end(), { 0x20, 0x26, 0x00 });     // Enter USB mode
    cmd.insert(cmd.end(), { 0x23, 0x00 });           // Sweep start Hz
    appendLe64(cmd, startHz);
    cmd.insert(cmd.end(), { 0x23, 0x10 });           // Sweep step Hz
    appendLe64(cmd, stepHz);
    cmd.insert(cmd.end(), { 0x21, 0x20 });           // Sweep points
    appendLe16(cmd, static_cast<uint16_t>(points));
    cmd.insert(cmd.end(), { 0x21, 0x22 });           // Values per frequency = 1
    appendLe16(cmd, 1);
    cmd.insert(cmd.end(), { 0x20, 0x40, avg });      // Averaging

    ::tcflush(m_fd, TCIFLUSH);
    if (!writeAll(cmd.data(), cmd.size(), 1000)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to write sweep setup");
        return false;
    }

    // 2. Settle 50 ms
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (isCancelled()) return false;

    // 3. Clear FIFO + settle 10 ms
    static constexpr uint8_t kClearFifo[3] = { 0x20, 0x30, 0x00 };
    if (!writeAll(kClearFifo, sizeof(kClearFifo), 500)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to clear LiteVNA FIFO");
        return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (isCancelled()) return false;

    // 4. Read points in chunks of up to 200
    out.freqsHz.resize(points);
    out.gammas.fill({ 0.0, 0.0 }, points);
    for (int i = 0; i < points; ++i) {
        out.freqsHz[i] = startHz + static_cast<uint64_t>(i) * stepHz;
    }

    std::vector<uint8_t> chunkBuf;
    int remaining = points;
    int checksumErrors = 0;

    while (remaining > 0) {
        if (isCancelled()) return false;
        const uint8_t chunk = static_cast<uint8_t>(std::min(remaining, 200));
        const uint8_t readCmd[3] = { 0x18, 0x30, chunk };
        if (!writeAll(readCmd, sizeof(readCmd), 500)) {
            if (errorOut) *errorOut = QStringLiteral("Failed to request FIFO chunk");
            return false;
        }

        chunkBuf.resize(static_cast<size_t>(chunk) * 32u);
        const int timeoutMs = std::max(2500, static_cast<int>(chunk) * 60 * static_cast<int>(avg));
        if (!readExact(chunkBuf.data(), chunkBuf.size(), timeoutMs)) {
            if (errorOut) *errorOut = QStringLiteral("Timeout reading sweep FIFO from LiteVNA");
            return false;
        }

        for (int i = 0; i < static_cast<int>(chunk); ++i) {
            const uint8_t *pkt = chunkBuf.data() + static_cast<size_t>(i) * 32u;
            uint16_t freqIdx = 0;
            std::complex<double> gamma;
            if (!parseFifoPacket(pkt, freqIdx, gamma)) {
                ++checksumErrors;
                continue;
            }
            if (freqIdx < static_cast<uint16_t>(points)) {
                out.gammas[freqIdx] = gamma;
            }
        }
        remaining -= static_cast<int>(chunk);
    }

    if (checksumErrors > points / 5) {
        if (errorOut) {
            *errorOut = QStringLiteral("Too many FIFO checksum errors (%1/%2)")
                            .arg(checksumErrors)
                            .arg(points);
        }
        return false;
    }

    return true;
}

std::complex<double> VnaProtocol::applySimErrorModel(uint64_t freqHz, std::complex<double> dutGamma) {
    // Mild realistic VNA systematic error terms (directivity, source match, tracking + port extension)
    const double f = static_cast<double>(freqHz);
    const std::complex<double> e00 = std::polar(0.025, 0.52 - 1.2e-10 * f);
    const std::complex<double> e11 = std::polar(0.032, -0.35 - 0.8e-10 * f);
    const std::complex<double> deltaE = std::polar(0.965, -2.0 * kPi * f * 0.14e-9);

    const std::complex<double> den = 1.0 - e11 * dutGamma;
    if (std::norm(den) < 1e-12) return e00;
    return e00 + (deltaE * dutGamma) / den;
}

VnaSweepData VnaProtocol::simulateSweep(uint64_t startHz,
                                        uint64_t stopHz,
                                        int points,
                                        SimTarget target,
                                        uint32_t noiseSeed) {
    points = std::clamp(points, 2, 1001);
    startHz = std::clamp(startHz, rf::kMinFreqHz, rf::kMaxFreqHz);
    stopHz = std::clamp(stopHz, startHz, rf::kMaxFreqHz);

    VnaSweepData data;
    data.freqsHz.resize(points);
    data.gammas.resize(points);

    const uint64_t stepHz = (points > 1 && stopHz > startHz)
                                ? (stopHz - startHz) / static_cast<uint64_t>(points - 1)
                                : 0ULL;
    const double centerHz = 0.5 * static_cast<double>(startHz + stopHz);

    for (int i = 0; i < points; ++i) {
        const uint64_t fHz = startHz + static_cast<uint64_t>(i) * stepHz;
        data.freqsHz[i] = fHz;

        std::complex<double> idealGamma{ 0.0, 0.0 };
        switch (target) {
        case SimTarget::Antenna:
            idealGamma = simulateAntennaGamma(static_cast<double>(fHz), centerHz);
            break;
        case SimTarget::CalOpen:
            idealGamma = { 1.0, 0.0 };
            break;
        case SimTarget::CalShort:
            idealGamma = { -1.0, 0.0 };
            break;
        case SimTarget::CalLoad:
            idealGamma = { 0.0, 0.0 };
            break;
        case SimTarget::CableOpen:
            idealGamma = simulateCoaxGamma(static_cast<double>(fHz), false);
            break;
        case SimTarget::CableShort:
            idealGamma = simulateCoaxGamma(static_cast<double>(fHz), true);
            break;
        }

        // Apply systematic VNA error model (inverted cleanly by SOL calibration)
        std::complex<double> meas = applySimErrorModel(fHz, idealGamma);

        // Add subtle realistic RF receiver noise
        const double noiseScale = (target == SimTarget::CalOpen || target == SimTarget::CalShort
                                   || target == SimTarget::CalLoad)
                                      ? 0.0012
                                      : 0.0022;
        const double nr = pseudoGaussian(fHz ^ static_cast<uint64_t>(i * 2654435761ULL), noiseSeed) * noiseScale;
        const double ni = pseudoGaussian((fHz + 17ULL) ^ static_cast<uint64_t>(i * 2246822519ULL), noiseSeed + 1u) * noiseScale;
        meas += std::complex<double>(nr, ni);

        data.gammas[i] = meas;
    }

    return data;
}
