#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <complex>
#include <cstring>

#include "backend.h"
#include "cal_store.h"
#include "rf_analyzer.h"
#include "smith_chart.h"
#include "swr_chart.h"
#include "theme.h"
#include "translator.h"
#include "vna_protocol.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

void writeLeI32(uint8_t *dst, int32_t v) {
    const uint32_t u = static_cast<uint32_t>(v);
    dst[0] = static_cast<uint8_t>(u & 0xFFu);
    dst[1] = static_cast<uint8_t>((u >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((u >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((u >> 24) & 0xFFu);
}

void writeLeU16(uint8_t *dst, uint16_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class DipStickTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        qmlRegisterType<SwrChartItem>("DipStick", 1, 0, "SwrChart");
        qmlRegisterType<SmithChartItem>("DipStick", 1, 0, "SmithChart");
    }

    // -------------------------------------------------------------------------
    // Omarchy Template Tests (Theme, Translator, i18n Catalogs)
    // -------------------------------------------------------------------------
    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // -------------------------------------------------------------------------
    // VnaProtocol Tests
    // -------------------------------------------------------------------------
    void vnaProtocolFifoPacketAndChecksum() {
        uint8_t pkt[32] = {};
        // fwd = 2000 + j0, rev = 500 - j250 => gamma = 0.25 - j0.125
        writeLeI32(pkt + 0, 2000);
        writeLeI32(pkt + 4, 0);
        writeLeI32(pkt + 8, 500);
        writeLeI32(pkt + 12, -250);
        writeLeU16(pkt + 24, 42);
        pkt[31] = VnaProtocol::computePacketChecksum(pkt);

        uint16_t idx = 0;
        std::complex<double> gamma;
        QVERIFY(VnaProtocol::parseFifoPacket(pkt, idx, gamma));
        QCOMPARE(idx, uint16_t(42));
        QVERIFY(std::abs(gamma.real() - 0.25) < 1e-9);
        QVERIFY(std::abs(gamma.imag() - (-0.125)) < 1e-9);

        // Corrupt checksum byte -> must reject
        pkt[31] ^= 0x01;
        QVERIFY(!VnaProtocol::parseFifoPacket(pkt, idx, gamma));

        // Battery mV -> percent clamping
        QCOMPARE(VnaProtocol::batteryPercentFromMv(3300), 0);
        QCOMPARE(VnaProtocol::batteryPercentFromMv(4200), 100);
        QCOMPARE(VnaProtocol::batteryPercentFromMv(3750), 50);
    }

    // -------------------------------------------------------------------------
    // RfAnalyzer Core Math, Antenna Analysis, SOL Cal, Cable & Coax Tests
    // -------------------------------------------------------------------------
    void rfAnalyzerCoreConversionsAndReRef() {
        // 50 ohm load => gamma = 0 => SWR 1.0, Z = 50 + j0
        const std::complex<double> g50(0.0, 0.0);
        QVERIFY(std::abs(rf::gammaToSwr(g50) - 1.0) < 1e-9);
        const auto z50 = rf::gammaToImpedance(g50, 50.0);
        QVERIFY(std::abs(z50.real() - 50.0) < 1e-9);
        QVERIFY(std::abs(z50.imag()) < 1e-9);

        // 100 ohm load in 50 ohm system => gamma = 1/3 => SWR = 2.0, RL ~ 9.542 dB
        const std::complex<double> g100(1.0 / 3.0, 0.0);
        QVERIFY(std::abs(rf::gammaToSwr(g100) - 2.0) < 1e-6);
        QVERIFY(std::abs(rf::gammaToReturnLossDb(g100) - 9.542425) < 1e-3);

        // 75 ohm load measured on 50 ohm VNA => gamma50 = 25/125 = 0.2
        // Re-referenced to 75 ohms => gamma75 = 0 => SWR = 1.0
        const std::complex<double> g75On50(0.2, 0.0);
        const auto g75Ref = rf::reReferenceGamma(g75On50, 75.0);
        QVERIFY(std::abs(g75Ref) < 1e-9);
        QVERIFY(std::abs(rf::gammaToSwr(g75Ref) - 1.0) < 1e-9);
    }

    void rfAnalyzerDipBandwidthAndTrimHints() {
        // Synthesize a clean resonant dipole at 14.125 MHz (between grid points)
        const double f0 = 14'125'000.0;
        const double q = 30.0;
        const double r0 = 55.0; // SWR 1.10 at resonance
        QVector<uint64_t> freqs;
        QVector<std::complex<double>> gammas;
        for (int i = 0; i <= 100; ++i) {
            const uint64_t f = 13'900'000ULL + static_cast<uint64_t>(i) * 5'000ULL;
            freqs.push_back(f);
            const double detune = (static_cast<double>(f) / f0) - (f0 / static_cast<double>(f));
            const std::complex<double> z(r0, q * r0 * detune);
            gammas.push_back((z - 50.0) / (z + 50.0));
        }

        // Target above dip => antenna is too long => SHORTEN
        const auto aShorten = rf::analyzeAntennaSweep(freqs, gammas, 14'250'000ULL, 50.0);
        QVERIFY(aShorten.flags & rf::FlagValid);
        QVERIFY(aShorten.flags & rf::FlagBwValid);
        QVERIFY(aShorten.bwHz > 200'000ULL);
        QVERIFY(std::abs(static_cast<double>(aShorten.bestFreqHz) - f0) < 3'000.0);
        QVERIFY(std::abs(aShorten.bestSwr - 1.10) < 0.05);
        QVERIFY(aShorten.trimHint.contains("SHORTEN"));

        // Target below dip => antenna is too short => LENGTHEN
        const auto aLengthen = rf::analyzeAntennaSweep(freqs, gammas, 14'000'000ULL, 50.0);
        QVERIFY(aLengthen.trimHint.contains("LENGTHEN"));

        // Target right on dip => ON TARGET
        const auto aOnTarget = rf::analyzeAntennaSweep(freqs, gammas, 14'125'000ULL, 50.0);
        QCOMPARE(aOnTarget.trimHint, QString("ON TARGET"));
        QCOMPARE(aOnTarget.verdict, QString("GOOD"));
        QCOMPARE(aOnTarget.stars, 5);
    }

    void rfAnalyzerSolCalibrationRecovery() {
        // Sweep 1..30 MHz with simulator's built-in VNA error model
        QVector<uint64_t> freqs;
        QVector<std::complex<double>> mOpen, mShort, mLoad;
        for (int i = 0; i <= 60; ++i) {
            const uint64_t f = 1'000'000ULL + static_cast<uint64_t>(i) * 500'000ULL;
            freqs.push_back(f);
            mOpen.push_back(VnaProtocol::applySimErrorModel(f, { 1.0, 0.0 }));
            mShort.push_back(VnaProtocol::applySimErrorModel(f, { -1.0, 0.0 }));
            mLoad.push_back(VnaProtocol::applySimErrorModel(f, { 0.0, 0.0 }));
        }

        QVERIFY(rf::checkOpenStandard(mOpen).ok);
        QVERIFY(rf::checkShortStandard(mShort, mOpen).ok);
        QVERIFY(rf::checkLoadStandard(mLoad, mOpen, mShort).ok);

        const auto cal = rf::computeSolCalibration(0, QStringLiteral("HF"), freqs, mOpen, mShort, mLoad);
        QVERIFY(cal.isValid());
        QVERIFY(cal.covers(3'500'000ULL, 29'700'000ULL));

        // Recover arbitrary known DUT reflection coefficient at an interpolated frequency
        const uint64_t testFreq = 14'234'500ULL;
        const std::complex<double> dutTrue(0.28, -0.34);
        const std::complex<double> rawMeas = VnaProtocol::applySimErrorModel(testFreq, dutTrue);
        const std::complex<double> recovered = cal.apply(testFreq, rawMeas);
        const double err = std::abs(recovered - dutTrue);
        QVERIFY2(err < 0.001, qPrintable(QString("SOL recovery error too high: %1").arg(err)));
    }

    void rfAnalyzerCableCheckAndCoaxTest() {
        // Simulator models 12.4 m RG-58 coax (VF = 0.66, Z0 = 50.8 ohm)
        const auto cableSweep = VnaProtocol::simulateSweep(
            2'000'000ULL, 160'000'000ULL, 201, SimTarget::CableOpen, 1);
        const auto cable = rf::analyzeCableCheck(cableSweep.freqsHz, cableSweep.gammas, 0.66);
        QVERIFY(cable.valid);
        QVERIFY(cable.lengthM > 10.0 && cable.lengthM < 15.0);
        QCOMPARE(cable.endState, QString("OPEN"));
        QVERIFY(!cable.losses.isEmpty());

        const auto openSw = VnaProtocol::simulateSweep(
            3'000'000ULL, 60'000'000ULL, 151, SimTarget::CableOpen, 2);
        const auto shortSw = VnaProtocol::simulateSweep(
            3'000'000ULL, 60'000'000ULL, 151, SimTarget::CableShort, 3);
        const auto coax = rf::analyzeCoaxTest(openSw.freqsHz, openSw.gammas, shortSw.gammas, 12.4);
        QVERIFY(coax.valid);
        QVERIFY2(coax.z0Ohms > 42.0 && coax.z0Ohms < 62.0,
                 qPrintable(QString("Unexpected Z0: %1").arg(coax.z0Ohms)));
        QVERIFY2(coax.vf > 0.55 && coax.vf < 0.78,
                 qPrintable(QString("Unexpected VF: %1").arg(coax.vf)));
    }

    // -------------------------------------------------------------------------
    // CalStore Round-Trip Persistence Test
    // -------------------------------------------------------------------------
    void calStoreAtomicSaveAndReload() {
        QTemporaryDir dir;
        const QString path = dir.filePath("calibrations.json");

        rf::SolCalibration cal;
        cal.rangeIndex = 0;
        cal.name = QStringLiteral("HF");
        cal.startHz = 1'500'000ULL;
        cal.stopHz = 30'500'000ULL;
        cal.timestamp = QStringLiteral("2026-12-13T05:00:00Z");
        cal.freqsHz = { 1'500'000ULL, 15'000'000ULL, 30'500'000ULL };
        cal.e00 = { { 0.01, -0.02 }, { 0.015, -0.01 }, { 0.02, 0.01 } };
        cal.e11 = { { -0.03, 0.01 }, { -0.02, 0.02 }, { -0.01, 0.03 } };
        cal.deltaE = { { 0.98, 0.01 }, { 0.97, -0.02 }, { 0.96, -0.03 } };

        {
            CalStore store(path);
            QVERIFY(store.upsert(cal));
        }
        QVERIFY(QFile::exists(path));

        CalStore reloaded(path);
        const auto found = reloaded.findByRange(0);
        QVERIFY(found.has_value());
        QCOMPARE(found->name, QString("HF"));
        QCOMPARE(found->freqsHz.size(), 3);
        QCOMPARE(found->freqsHz[1], 15'000'000ULL);
        QVERIFY(std::abs(found->e00[0] - cal.e00[0]) < 1e-9);
        QVERIFY(std::abs(found->deltaE[2] - cal.deltaE[2]) < 1e-9);

        QVERIFY(reloaded.removeRange(0));
        QVERIFY(!reloaded.findByRange(0).has_value());
    }

    // -------------------------------------------------------------------------
    // Backend Simulator Integration Tests
    // -------------------------------------------------------------------------
    void backendSimulatorEndToEnd() {
        QTemporaryDir dir;
        Backend backend(dir.filePath("cals.json"), /*forceSimulate=*/true);
        QVERIFY(backend.simulating());
        QVERIFY(backend.connected());

        // Initial automatic sweep completes
        QTRY_VERIFY(!backend.sweeping());
        QTRY_VERIFY(!backend.sweepPoints().isEmpty());
        QVERIFY(backend.targetSwr() >= 1.0);
        QVERIFY(backend.verdict() != "--");

        // Band switching, ITU region, sub-mode, Z0
        const int origBand = backend.bandIndex();
        backend.nextBand();
        QCOMPARE(backend.bandIndex(), origBand + 1);
        QTRY_VERIFY(!backend.sweeping());

        backend.setItuRegion(1);
        QCOMPARE(backend.ituRegion(), 1);
        QTRY_VERIFY(!backend.sweeping());

        const int origSub = backend.subMode();
        backend.cycleSubMode();
        QVERIFY(backend.subMode() != origSub || backend.currentSubModeName() == "BAND");

        backend.setRefImpedance(75);
        QCOMPARE(backend.refImpedance(), 75);
        backend.setRefImpedance(50);

        // Multi-band scan (HF)
        backend.runMultiBandScan(0);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && !backend.multiBandResults().isEmpty(), 5000);
        QVERIFY(backend.multiBandResults().size() >= 5);

        // Cable check
        backend.runCableCheck();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && backend.cableLengthText() != "--", 5000);
        QCOMPARE(backend.cableEndState(), QString("OPEN"));
        QVERIFY(!backend.cableLosses().isEmpty());

        // Coax Z0 & VF test
        backend.startCoaxTest();
        backend.setCoaxKnownLengthM(12.4);
        backend.captureCoaxOpen();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && backend.coaxTestStep() == 1, 5000);
        backend.captureCoaxShort();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && backend.coaxTestStep() == 2, 5000);
        QVERIFY(backend.coaxZ0Text() != "--");
        QVERIFY(backend.coaxVfText() != "--");

        // Full 3-step SOL Calibration Wizard flow
        backend.startCalibration(0);
        QCOMPARE(backend.calStep(), 1);
        backend.captureCalStep(); // OPEN
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && backend.calStep() == 2, 5000);
        backend.captureCalStep(); // SHORT
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && backend.calStep() == 3, 5000);
        backend.captureCalStep(); // LOAD
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sweeping() && backend.calStep() == 4, 5000);
        QVERIFY(backend.calWarning().isEmpty());

        // Select 20m (band index 5, inside HF cal range) -> CAL OK
        backend.selectBand(5);
        QTRY_VERIFY(!backend.sweeping());
        QVERIFY(backend.hasCalForCurrentBand());
        QCOMPARE(backend.calStatusText(), QString("CAL OK"));
    }

    // -------------------------------------------------------------------------
    // Real Main.qml Window Offscreen Test
    // -------------------------------------------------------------------------
    void windowLoadsAndAnswersTheKeyboard() {
        QTemporaryDir dir;
        qputenv("DIPSTICK_SIMULATE", "1");

        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("cals.json"));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Initial simulated sweep populates the hero SWR readout
        QTRY_VERIFY(!backend.sweeping() && !backend.sweepPoints().isEmpty());
        auto *heroSwr = item(window->contentItem(), "heroSwr");
        QVERIFY(heroSwr);
        QVERIFY(heroSwr->property("text").toString() != "--");

        // Highlighted Sweep button caption reads on the accent (black on fallback yellow)
        auto *sweepBtn = item(window->contentItem(), "sweepButton");
        QVERIFY(sweepBtn);
        QCOMPARE(sweepBtn->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 theme.accentForeground());

        // Switch modes via keyboard shortcuts 1..6
        QTest::keyClick(window, Qt::Key_2);
        QTRY_COMPARE(backend.mode(), 1);
        QTest::keyClick(window, Qt::Key_3);
        QTRY_COMPARE(backend.mode(), 2);
        QTest::keyClick(window, Qt::Key_4);
        QTRY_COMPARE(backend.mode(), 3);
        QTest::keyClick(window, Qt::Key_5);
        QTRY_COMPARE(backend.mode(), 4);
        QTest::keyClick(window, Qt::Key_6);
        QTRY_COMPARE(backend.mode(), 5);
        QTest::keyClick(window, Qt::Key_1);
        QTRY_COMPARE(backend.mode(), 0);

        // Open and close the ? shortcuts overlay
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
        qunsetenv("DIPSTICK_SIMULATE");
    }
};

QTEST_MAIN(DipStickTests)
#include "dipstick_tests.moc"
