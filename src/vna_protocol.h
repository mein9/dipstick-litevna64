#pragma once

#include <QString>
#include <QVector>

#include <atomic>
#include <complex>
#include <cstdint>
#include <memory>

struct VnaDeviceInfo {
    uint8_t variant = 0;
    uint8_t protocol = 0;
    uint8_t hwRev = 0;
    uint8_t fwMajor = 0;
    uint8_t fwMinor = 0;
    int batteryMv = 0;
    int batteryPct = 0;
    QString portPath;

    QString label() const;
};

struct VnaSweepData {
    QVector<uint64_t> freqsHz;
    QVector<std::complex<double>> gammas;
};

enum class SimTarget {
    Antenna,
    CalOpen,
    CalShort,
    CalLoad,
    CableOpen,
    CableShort
};

class VnaProtocol {
public:
    explicit VnaProtocol(std::shared_ptr<std::atomic<bool>> cancelFlag = nullptr);
    ~VnaProtocol();

    VnaProtocol(const VnaProtocol &) = delete;
    VnaProtocol &operator=(const VnaProtocol &) = delete;

    // Hardware discovery & connection
    static QString discoverPort();
    static int batteryPercentFromMv(int mv);
    static uint8_t computePacketChecksum(const uint8_t pkt[31]);
    static bool parseFifoPacket(const uint8_t pkt[32],
                                uint16_t &freqIndexOut,
                                std::complex<double> &gammaOut);

    bool connectDevice(const QString &portPath = {}, QString *errorOut = nullptr);
    void disconnectDevice();
    void leaveUsbMode();
    bool isOpen() const { return m_fd >= 0; }
    const VnaDeviceInfo &deviceInfo() const { return m_info; }

    bool refreshBattery(int &mvOut, int &pctOut);

    // Hardware sweep (LiteVNA 64 binary protocol)
    bool sweepHardware(uint64_t startHz,
                       uint64_t stopHz,
                       int points,
                       uint8_t avg,
                       VnaSweepData &out,
                       QString *errorOut = nullptr);

    // Realistic RF simulator (for no-hardware / tests / look screenshots)
    static VnaSweepData simulateSweep(uint64_t startHz,
                                      uint64_t stopHz,
                                      int points,
                                      SimTarget target = SimTarget::Antenna,
                                      uint32_t noiseSeed = 0);

    // Applies the simulator's built-in VNA error model (inverted by SOL cal)
    static std::complex<double> applySimErrorModel(uint64_t freqHz, std::complex<double> dutGamma);

private:
    bool isCancelled() const { return m_cancel && m_cancel->load(std::memory_order_relaxed); }
    static bool isSafeRegister(uint8_t addr);
    bool writeAll(const uint8_t *data, size_t len, int timeoutMs);
    bool readExact(uint8_t *buf, size_t len, int timeoutMs);
    bool resync();
    bool readReg1(uint8_t addr, uint8_t &valOut);
    bool readReg2(uint8_t addr, uint16_t &valOut);

    int m_fd = -1;
    VnaDeviceInfo m_info;
    std::shared_ptr<std::atomic<bool>> m_cancel;
};
