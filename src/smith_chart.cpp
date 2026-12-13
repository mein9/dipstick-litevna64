#include "smith_chart.h"

#include <QFont>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace {

bool sameDouble(double a, double b) {
    return std::abs(a - b) <= 1e-12 * std::max(1.0, std::max(std::abs(a), std::abs(b)));
}

QColor withAlpha(QColor c, qreal alpha) {
    c.setAlphaF(std::clamp(alpha, 0.0, 1.0));
    return c;
}

void clampGamma(double &re, double &im) {
    const double mag = std::hypot(re, im);
    if (mag > 1.0) {
        re /= mag;
        im /= mag;
    }
}

QString formatImpedance(double re, double im) {
    const double denomRe = 1.0 - re;
    const double denomIm = -im;
    const double denomMag2 = denomRe * denomRe + denomIm * denomIm;
    if (denomMag2 < 1e-9) {
        return QStringLiteral("Z ∞ Ω");
    }
    const double rNorm = (1.0 - re * re - im * im) / denomMag2;
    const double xNorm = (2.0 * im) / denomMag2;
    const double rOhm = std::max(0.0, rNorm * 50.0);
    const double xOhm = xNorm * 50.0;

    const QChar sign = (xOhm < 0.0) ? QChar(u'−') : QChar(u'+');
    const double absX = std::abs(xOhm);
    const int rDec = (rOhm >= 100.0) ? 0 : 1;
    const int xDec = (absX >= 100.0) ? 0 : 1;
    return QStringLiteral("%1 %2 j%3 Ω")
        .arg(QString::number(rOhm, 'f', rDec))
        .arg(sign)
        .arg(QString::number(absX, 'f', xDec));
}

} // namespace

SmithChartItem::SmithChartItem(QQuickItem *parent)
    : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
    setOpaquePainting(false);
}

void SmithChartItem::setPoints(const QVariantList &points) {
    m_points = points;
    m_samples.clear();
    m_samples.reserve(points.size());

    for (const QVariant &item : points) {
        const QVariantMap map = item.toMap();
        double freq = map.value(QStringLiteral("freqMHz"), 0.0).toDouble();
        double swr = map.value(QStringLiteral("swr"), 1.0).toDouble();
        double re = map.value(QStringLiteral("re"), 0.0).toDouble();
        double im = map.value(QStringLiteral("im"), 0.0).toDouble();

        if (!std::isfinite(freq)) {
            freq = 0.0;
        }
        if (!std::isfinite(swr) || swr < 1.0) {
            swr = 1.0;
        }
        if (!std::isfinite(re) || !std::isfinite(im)) {
            continue;
        }

        m_samples.push_back(SamplePoint{freq, swr, re, im});
    }

    emit pointsChanged();
    update();
}

void SmithChartItem::setMarkerIndex(int index) {
    if (m_markerIndex == index) {
        return;
    }
    m_markerIndex = index;
    emit markerIndexChanged();
    update();
}

void SmithChartItem::setBestIndex(int index) {
    if (m_bestIndex == index) {
        return;
    }
    m_bestIndex = index;
    emit bestIndexChanged();
    update();
}

void SmithChartItem::setTargetFreqMHz(double freq) {
    if (!std::isfinite(freq) || sameDouble(m_targetFreqMHz, freq)) {
        return;
    }
    m_targetFreqMHz = freq;
    emit targetFreqMHzChanged();
    update();
}

void SmithChartItem::setBackgroundColor(const QColor &color) {
    if (m_backgroundColor == color) {
        return;
    }
    m_backgroundColor = color;
    emit backgroundColorChanged();
    update();
}

void SmithChartItem::setForegroundColor(const QColor &color) {
    if (m_foregroundColor == color) {
        return;
    }
    m_foregroundColor = color;
    emit foregroundColorChanged();
    update();
}

void SmithChartItem::setAccentColor(const QColor &color) {
    if (m_accentColor == color) {
        return;
    }
    m_accentColor = color;
    emit accentColorChanged();
    update();
}

void SmithChartItem::setMutedColor(const QColor &color) {
    if (m_mutedColor == color) {
        return;
    }
    m_mutedColor = color;
    emit mutedColorChanged();
    update();
}

void SmithChartItem::setGoodColor(const QColor &color) {
    if (m_goodColor == color) {
        return;
    }
    m_goodColor = color;
    emit goodColorChanged();
    update();
}

void SmithChartItem::setWarnColor(const QColor &color) {
    if (m_warnColor == color) {
        return;
    }
    m_warnColor = color;
    emit warnColorChanged();
    update();
}

void SmithChartItem::setSelectionColor(const QColor &color) {
    if (m_selectionColor == color) {
        return;
    }
    m_selectionColor = color;
    emit selectionColorChanged();
    update();
}

void SmithChartItem::chartGeometry(QPointF &center, double &radius) const {
    const double minDim = std::min(width(), height());
    const double pad = std::clamp(minDim * 0.11, 14.0, 26.0);
    radius = std::max(0.0, minDim * 0.5 - pad);
    center = QPointF(width() * 0.5, height() * 0.5);
}

QPointF SmithChartItem::gammaToScreen(double re, double im, const QPointF &center, double radius) const {
    clampGamma(re, im);
    return QPointF(center.x() + re * radius, center.y() - im * radius);
}

void SmithChartItem::updateMarkerFromPos(const QPointF &pos) {
    if (m_samples.isEmpty()) {
        return;
    }

    QPointF center;
    double radius = 0.0;
    chartGeometry(center, radius);
    if (radius <= 1.0) {
        return;
    }

    int bestIdx = 0;
    double bestDist2 = std::numeric_limits<double>::infinity();
    for (int i = 0; i < m_samples.size(); ++i) {
        const QPointF sp = gammaToScreen(m_samples[i].re, m_samples[i].im, center, radius);
        const double dx = sp.x() - pos.x();
        const double dy = sp.y() - pos.y();
        const double d2 = dx * dx + dy * dy;
        if (d2 < bestDist2) {
            bestDist2 = d2;
            bestIdx = i;
        }
    }

    setMarkerIndex(bestIdx);
}

void SmithChartItem::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && !m_samples.isEmpty()) {
        updateMarkerFromPos(event->position());
        event->accept();
        return;
    }
    event->ignore();
}

void SmithChartItem::mouseMoveEvent(QMouseEvent *event) {
    if ((event->buttons() & Qt::LeftButton) && !m_samples.isEmpty()) {
        updateMarkerFromPos(event->position());
        event->accept();
        return;
    }
    event->ignore();
}

void SmithChartItem::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        event->accept();
        return;
    }
    event->ignore();
}

void SmithChartItem::paint(QPainter *p) {
    if (!p || width() < 20.0 || height() < 20.0) {
        return;
    }

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF fullRect(0.0, 0.0, width(), height());
    if (m_backgroundColor.isValid() && m_backgroundColor.alpha() > 0) {
        p->fillRect(fullRect, m_backgroundColor);
    }

    const bool isLight = m_backgroundColor.isValid() && m_backgroundColor.lightnessF() > 0.5;

    QPointF center;
    double R = 0.0;
    chartGeometry(center, R);
    if (R < 16.0) {
        p->restore();
        return;
    }

    QPainterPath unitCircle;
    unitCircle.addEllipse(center, R, R);

    // Subtle interior fill for the Smith disk
    const QColor diskFill = isLight ? withAlpha(m_foregroundColor, 0.025) : withAlpha(m_foregroundColor, 0.03);
    p->setPen(Qt::NoPen);
    p->setBrush(diskFill);
    p->drawPath(unitCircle);

    // Clipped Smith grid: constant resistance circles, constant reactance arcs, real axis, SWR=2.0 circle
    {
        p->save();
        p->setClipPath(unitCircle);

        const QColor gridMinor = withAlpha(m_mutedColor, isLight ? 0.28 : 0.22);
        const QColor gridMajor = withAlpha(m_mutedColor, isLight ? 0.45 : 0.36);

        // Constant normalized reactance arcs: x = ±0.2, ±0.5, ±1.0, ±2.0, ±5.0
        constexpr std::array<double, 5> kReactances = {0.2, 0.5, 1.0, 2.0, 5.0};
        for (double xMag : kReactances) {
            const bool isPrimary = sameDouble(xMag, 1.0);
            p->setPen(QPen(isPrimary ? gridMajor : gridMinor, isPrimary ? 1.05 : 0.85));
            p->setBrush(Qt::NoBrush);

            const double arcR = R / xMag;
            // +jx (upper half, inductive)
            const QPointF cPos(center.x() + R, center.y() - arcR);
            p->drawEllipse(cPos, arcR, arcR);
            // -jx (lower half, capacitive)
            const QPointF cNeg(center.x() + R, center.y() + arcR);
            p->drawEllipse(cNeg, arcR, arcR);
        }

        // Constant normalized resistance circles: r = 0.2, 0.5, 1.0, 2.0, 5.0
        constexpr std::array<double, 5> kResistances = {0.2, 0.5, 1.0, 2.0, 5.0};
        for (double r : kResistances) {
            const bool isPrimary = sameDouble(r, 1.0);
            p->setPen(QPen(isPrimary ? gridMajor : gridMinor, isPrimary ? 1.15 : 0.85));
            p->setBrush(Qt::NoBrush);

            const double cx = center.x() + (r / (r + 1.0)) * R;
            const double cr = R / (r + 1.0);
            p->drawEllipse(QPointF(cx, center.y()), cr, cr);
        }

        // Horizontal real axis
        p->setPen(QPen(gridMajor, 1.0));
        p->drawLine(QPointF(center.x() - R, center.y()), QPointF(center.x() + R, center.y()));

        // Subtle dashed SWR = 2.0 circle (|Gamma| = 1/3)
        const double swr2R = R / 3.0;
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(m_goodColor, isLight ? 0.055 : 0.05));
        p->drawEllipse(center, swr2R, swr2R);

        QPen swr2Pen(withAlpha(m_warnColor.isValid() ? m_warnColor : m_goodColor, isLight ? 0.62 : 0.52),
                     1.1, Qt::DashLine);
        p->setPen(swr2Pen);
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(center, swr2R, swr2R);

        // Subtle center 50-ohm crosshair
        p->setPen(QPen(withAlpha(m_goodColor, isLight ? 0.65 : 0.55), 1.0));
        p->drawLine(QPointF(center.x() - 4.0, center.y()), QPointF(center.x() + 4.0, center.y()));
        p->drawLine(QPointF(center.x(), center.y() - 4.0), QPointF(center.x(), center.y() + 4.0));

        p->restore();
    }

    // Outer unit circle (|Gamma| = 1)
    p->setPen(QPen(withAlpha(m_mutedColor, isLight ? 0.58 : 0.48), 1.3));
    p->setBrush(Qt::NoBrush);
    p->drawEllipse(center, R, R);

    // Crisp subtle numeric labels
    if (R >= 46.0) {
        QFont labelFont = p->font();
        labelFont.setPixelSize(R >= 95.0 ? 10 : 9);
        labelFont.setWeight(QFont::Medium);
        p->setFont(labelFont);
        const QFontMetricsF fm(labelFont);

        const QColor labelColor = withAlpha(m_mutedColor, isLight ? 0.88 : 0.80);
        p->setPen(labelColor);

        // Resistance labels along real axis
        struct ResLabel {
            double r;
            const char *text;
        };
        constexpr std::array<ResLabel, 5> kResLabels = {{
            {0.2, "0.2"},
            {0.5, "0.5"},
            {1.0, "1"},
            {2.0, "2"},
            {5.0, "5"},
        }};
        for (const ResLabel &rl : kResLabels) {
            const double u = (rl.r - 1.0) / (rl.r + 1.0);
            const double lx = center.x() + u * R;
            const QString txt = QString::fromLatin1(rl.text);
            const double tw = fm.horizontalAdvance(txt);
            const QRectF box(lx + 2.0, center.y() - fm.height() - 1.0, tw + 2.0, fm.height());
            p->drawText(box, Qt::AlignLeft | Qt::AlignBottom, txt);
        }

        // Reactance labels around outer rim: j0.5, j1, j2, -j0.5, -j1, -j2
        struct ReactLabel {
            double x;
            const char *text;
        };
        constexpr std::array<ReactLabel, 6> kReactLabels = {{
            {0.5, "j0.5"},
            {1.0, "j1"},
            {2.0, "j2"},
            {-0.5, "-j0.5"},
            {-1.0, "-j1"},
            {-2.0, "-j2"},
        }};
        const double outerOffset = (R >= 95.0) ? 12.0 : 10.0;
        for (const ReactLabel &xl : kReactLabels) {
            const double x2 = xl.x * xl.x;
            const double u = (x2 - 1.0) / (x2 + 1.0);
            const double v = (2.0 * xl.x) / (x2 + 1.0);
            const double lx = center.x() + u * (R + outerOffset);
            const double ly = center.y() - v * (R + outerOffset);

            const QString txt = QString::fromLatin1(xl.text);
            const double tw = fm.horizontalAdvance(txt) + 4.0;
            const double th = fm.height();
            const QRectF box(lx - tw * 0.5, ly - th * 0.5, tw, th);
            p->drawText(box, Qt::AlignCenter, txt);
        }
    }

    // Empty state
    if (m_samples.isEmpty()) {
        QFont emptyFont = p->font();
        emptyFont.setPixelSize(11);
        emptyFont.setWeight(QFont::Medium);
        p->setFont(emptyFont);
        const QFontMetricsF efm(emptyFont);

        const QString msg = QStringLiteral("No sweep data");
        const double pw = efm.horizontalAdvance(msg) + 18.0;
        const double ph = efm.height() + 8.0;
        const QRectF pill(center.x() - pw * 0.5, center.y() - ph * 0.5, pw, ph);

        p->setPen(QPen(withAlpha(m_mutedColor, 0.35), 1.0));
        p->setBrush(withAlpha(m_backgroundColor, 0.88));
        p->drawRoundedRect(pill, 6.0, 6.0);

        p->setPen(withAlpha(m_mutedColor, 0.90));
        p->drawText(pill, Qt::AlignCenter, msg);
        p->restore();
        return;
    }

    // S11 trajectory polyline
    QVector<QPointF> screenPts;
    screenPts.reserve(m_samples.size());
    for (const SamplePoint &pt : m_samples) {
        screenPts.push_back(gammaToScreen(pt.re, pt.im, center, R));
    }

    if (screenPts.size() >= 2) {
        QPainterPath tracePath;
        tracePath.moveTo(screenPts.constFirst());
        for (int i = 1; i < screenPts.size(); ++i) {
            tracePath.lineTo(screenPts[i]);
        }

        // Subtle outer glow for trace contrast
        p->setPen(QPen(withAlpha(m_accentColor, isLight ? 0.16 : 0.22), 5.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPath(tracePath);

        p->setPen(QPen(m_accentColor, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(tracePath);

        // Start dot (low frequency end)
        const QPointF startPt = screenPts.constFirst();
        p->setPen(QPen(m_accentColor, 1.8));
        p->setBrush(m_backgroundColor);
        p->drawEllipse(startPt, 3.4, 3.4);

        // Direction arrowhead at end of trace (high frequency end)
        const QPointF endPt = screenPts.constLast();
        QPointF prevPt = screenPts[screenPts.size() - 2];
        for (int i = screenPts.size() - 2; i >= 0; --i) {
            if (std::hypot(endPt.x() - screenPts[i].x(), endPt.y() - screenPts[i].y()) >= 6.0) {
                prevPt = screenPts[i];
                break;
            }
        }
        const double dx = endPt.x() - prevPt.x();
        const double dy = endPt.y() - prevPt.y();
        const double segLen = std::hypot(dx, dy);
        if (segLen > 1e-3) {
            const double ux = dx / segLen;
            const double uy = dy / segLen;
            const double px = -uy;
            const double py = ux;
            const double arrowLen = 8.0;
            const double arrowHalfW = 4.2;

            QPainterPath arrow;
            arrow.moveTo(endPt);
            arrow.lineTo(endPt.x() - ux * arrowLen + px * arrowHalfW,
                         endPt.y() - uy * arrowLen + py * arrowHalfW);
            arrow.lineTo(endPt.x() - ux * arrowLen - px * arrowHalfW,
                         endPt.y() - uy * arrowLen - py * arrowHalfW);
            arrow.closeSubpath();

            p->setPen(Qt::NoPen);
            p->setBrush(m_accentColor);
            p->drawPath(arrow);
        } else {
            p->setPen(Qt::NoPen);
            p->setBrush(m_accentColor);
            p->drawEllipse(endPt, 3.2, 3.2);
        }
    } else {
        p->setPen(Qt::NoPen);
        p->setBrush(m_accentColor);
        p->drawEllipse(screenPts.constFirst(), 4.0, 4.0);
    }

    // Subtle target frequency diamond marker on the trace
    if (m_targetFreqMHz > 0.0 && m_samples.size() >= 2) {
        const double f0 = m_samples.constFirst().freqMHz;
        const double f1 = m_samples.constLast().freqMHz;
        const double lo = std::min(f0, f1);
        const double hi = std::max(f0, f1);
        if (m_targetFreqMHz >= lo && m_targetFreqMHz <= hi) {
            int nearest = 0;
            double bestDf = std::numeric_limits<double>::infinity();
            for (int i = 0; i < m_samples.size(); ++i) {
                const double df = std::abs(m_samples[i].freqMHz - m_targetFreqMHz);
                if (df < bestDf) {
                    bestDf = df;
                    nearest = i;
                }
            }
            const QPointF tp = screenPts[nearest];
            constexpr double d = 4.5;
            QPainterPath diamond;
            diamond.moveTo(tp.x(), tp.y() - d);
            diamond.lineTo(tp.x() + d, tp.y());
            diamond.lineTo(tp.x(), tp.y() + d);
            diamond.lineTo(tp.x() - d, tp.y());
            diamond.closeSubpath();

            p->setPen(QPen(m_backgroundColor, 1.5));
            p->setBrush(withAlpha(m_foregroundColor, 0.85));
            p->drawPath(diamond);
        }
    }

    // Best-dip marker
    if (m_bestIndex >= 0 && m_bestIndex < screenPts.size()) {
        const QPointF bp = screenPts[m_bestIndex];
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(m_goodColor, 0.26));
        p->drawEllipse(bp, 9.5, 9.5);

        p->setPen(QPen(m_backgroundColor, 2.0));
        p->setBrush(m_goodColor);
        p->drawEllipse(bp, 4.6, 4.6);
    }

    // Selected interactive marker crosshair & ring dot
    if (m_markerIndex >= 0 && m_markerIndex < screenPts.size()) {
        const QPointF mp = screenPts[m_markerIndex];

        // Subtle crosshair clipped inside the unit circle
        p->save();
        p->setClipPath(unitCircle);
        p->setPen(QPen(withAlpha(m_foregroundColor, isLight ? 0.32 : 0.28), 1.0, Qt::DashLine));
        p->drawLine(QPointF(mp.x() - 16.0, mp.y()), QPointF(mp.x() + 16.0, mp.y()));
        p->drawLine(QPointF(mp.x(), mp.y() - 16.0), QPointF(mp.x(), mp.y() + 16.0));
        p->restore();

        // Outer halo + crisp ring dot
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(m_selectionColor.isValid() ? m_selectionColor : m_accentColor, 0.28));
        p->drawEllipse(mp, 9.0, 9.0);

        p->setPen(QPen(m_foregroundColor, 1.8));
        p->setBrush(m_accentColor);
        p->drawEllipse(mp, 4.5, 4.5);

        // Compact corner impedance readout if space allows
        if (width() >= 190.0 && height() >= 170.0) {
            QFont zFont = p->font();
            zFont.setPixelSize(10);
            zFont.setWeight(QFont::Medium);
            p->setFont(zFont);
            const QFontMetricsF zfm(zFont);

            const SamplePoint &sp = m_samples[m_markerIndex];
            const QString zText = formatImpedance(sp.re, sp.im);
            const double tw = zfm.horizontalAdvance(zText);
            const QRectF zBox(8.0, height() - zfm.height() - 6.0, tw + 4.0, zfm.height());
            p->setPen(withAlpha(m_foregroundColor, isLight ? 0.85 : 0.80));
            p->drawText(zBox, Qt::AlignLeft | Qt::AlignVCenter, zText);
        }
    }

    p->restore();
}
