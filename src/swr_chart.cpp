#include "swr_chart.h"

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr double kMinSwr = 1.0;
constexpr double kLeftMargin = 44.0;
constexpr double kRightMargin = 16.0;
constexpr double kTopMargin = 20.0;
constexpr double kBottomMargin = 28.0;

bool sameDouble(double a, double b) {
    return std::abs(a - b) <= 1e-12 * std::max(1.0, std::max(std::abs(a), std::abs(b)));
}

QColor withAlpha(QColor c, qreal alpha) {
    c.setAlphaF(std::clamp(alpha, 0.0, 1.0));
    return c;
}

QString formatFreqMHz(double freqMHz, double spanMHz) {
    int decimals = 2;
    if (spanMHz < 0.05) {
        decimals = 4;
    } else if (spanMHz < 0.8) {
        decimals = 3;
    } else if (spanMHz < 12.0) {
        decimals = 2;
    } else if (spanMHz < 150.0) {
        decimals = 1;
    } else {
        decimals = 0;
    }
    return QString::number(freqMHz, 'f', decimals);
}

QString formatSwrValue(double swr) {
    if (!std::isfinite(swr) || swr >= 99.9) {
        return QStringLiteral("∞");
    }
    if (swr >= 10.0) {
        return QString::number(swr, 'f', 1);
    }
    return QString::number(swr, 'f', 2);
}

} // namespace

SwrChartItem::SwrChartItem(QQuickItem *parent)
    : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
    setOpaquePainting(false);
}

void SwrChartItem::setPoints(const QVariantList &points) {
    m_points = points;
    m_samples.clear();
    m_samples.reserve(points.size());

    for (const QVariant &item : points) {
        const QVariantMap map = item.toMap();
        bool okFreq = false;
        const double freq = map.value(QStringLiteral("freqMHz")).toDouble(&okFreq);
        if (!okFreq || !std::isfinite(freq)) {
            continue;
        }

        double swr = map.value(QStringLiteral("swr"), 1.0).toDouble();
        if (!std::isfinite(swr)) {
            swr = 999.0;
        } else if (swr < kMinSwr) {
            swr = kMinSwr;
        }

        double re = map.value(QStringLiteral("re"), 0.0).toDouble();
        double im = map.value(QStringLiteral("im"), 0.0).toDouble();
        if (!std::isfinite(re)) {
            re = 0.0;
        }
        if (!std::isfinite(im)) {
            im = 0.0;
        }

        m_samples.push_back(SamplePoint{freq, swr, re, im});
    }

    emit pointsChanged();
    update();
}

void SwrChartItem::setBandLoMHz(double freq) {
    if (!std::isfinite(freq) || sameDouble(m_bandLoMHz, freq)) {
        return;
    }
    m_bandLoMHz = freq;
    emit bandLoMHzChanged();
    update();
}

void SwrChartItem::setBandHiMHz(double freq) {
    if (!std::isfinite(freq) || sameDouble(m_bandHiMHz, freq)) {
        return;
    }
    m_bandHiMHz = freq;
    emit bandHiMHzChanged();
    update();
}

void SwrChartItem::setTargetFreqMHz(double freq) {
    if (!std::isfinite(freq) || sameDouble(m_targetFreqMHz, freq)) {
        return;
    }
    m_targetFreqMHz = freq;
    emit targetFreqMHzChanged();
    update();
}

void SwrChartItem::setBestFreqMHz(double freq) {
    if (!std::isfinite(freq) || sameDouble(m_bestFreqMHz, freq)) {
        return;
    }
    m_bestFreqMHz = freq;
    emit bestFreqMHzChanged();
    update();
}

void SwrChartItem::setBestSwr(double swr) {
    if (!std::isfinite(swr) || sameDouble(m_bestSwr, swr)) {
        return;
    }
    m_bestSwr = swr;
    emit bestSwrChanged();
    update();
}

void SwrChartItem::setMarkerIndex(int index) {
    if (m_markerIndex == index) {
        return;
    }
    m_markerIndex = index;
    emit markerIndexChanged();
    update();
}

void SwrChartItem::setMaxSwr(double maxSwr) {
    if (!std::isfinite(maxSwr)) {
        return;
    }
    const double clamped = std::clamp(maxSwr, 2.0, 20.0);
    if (sameDouble(m_maxSwr, clamped)) {
        return;
    }
    m_maxSwr = clamped;
    emit maxSwrChanged();
    update();
}

void SwrChartItem::setBackgroundColor(const QColor &color) {
    if (m_backgroundColor == color) {
        return;
    }
    m_backgroundColor = color;
    emit backgroundColorChanged();
    update();
}

void SwrChartItem::setForegroundColor(const QColor &color) {
    if (m_foregroundColor == color) {
        return;
    }
    m_foregroundColor = color;
    emit foregroundColorChanged();
    update();
}

void SwrChartItem::setAccentColor(const QColor &color) {
    if (m_accentColor == color) {
        return;
    }
    m_accentColor = color;
    emit accentColorChanged();
    update();
}

void SwrChartItem::setMutedColor(const QColor &color) {
    if (m_mutedColor == color) {
        return;
    }
    m_mutedColor = color;
    emit mutedColorChanged();
    update();
}

void SwrChartItem::setGoodColor(const QColor &color) {
    if (m_goodColor == color) {
        return;
    }
    m_goodColor = color;
    emit goodColorChanged();
    update();
}

void SwrChartItem::setWarnColor(const QColor &color) {
    if (m_warnColor == color) {
        return;
    }
    m_warnColor = color;
    emit warnColorChanged();
    update();
}

void SwrChartItem::setBadColor(const QColor &color) {
    if (m_badColor == color) {
        return;
    }
    m_badColor = color;
    emit badColorChanged();
    update();
}

void SwrChartItem::setSelectionColor(const QColor &color) {
    if (m_selectionColor == color) {
        return;
    }
    m_selectionColor = color;
    emit selectionColorChanged();
    update();
}

QRectF SwrChartItem::plotRect() const {
    const double w = width();
    const double h = height();
    const double left = std::min(kLeftMargin, w * 0.25);
    const double right = std::min(kRightMargin, w * 0.1);
    const double top = std::min(kTopMargin, h * 0.15);
    const double bottom = std::min(kBottomMargin, h * 0.2);
    return QRectF(left, top, std::max(0.0, w - left - right), std::max(0.0, h - top - bottom));
}

void SwrChartItem::computeFreqBounds(double &minFreq, double &maxFreq) const {
    if (m_samples.isEmpty()) {
        if (m_bandLoMHz > 0.0 && m_bandHiMHz > m_bandLoMHz) {
            const double pad = (m_bandHiMHz - m_bandLoMHz) * 0.15;
            minFreq = m_bandLoMHz - pad;
            maxFreq = m_bandHiMHz + pad;
        } else {
            minFreq = 14.0;
            maxFreq = 14.35;
        }
        return;
    }

    minFreq = m_samples.constFirst().freqMHz;
    maxFreq = minFreq;
    for (const SamplePoint &pt : m_samples) {
        if (pt.freqMHz < minFreq) {
            minFreq = pt.freqMHz;
        }
        if (pt.freqMHz > maxFreq) {
            maxFreq = pt.freqMHz;
        }
    }

    if (sameDouble(minFreq, maxFreq)) {
        const double pad = std::max(0.05, std::abs(minFreq) * 0.01);
        minFreq -= pad;
        maxFreq += pad;
    }
}

void SwrChartItem::updateMarkerFromX(double x) {
    if (m_samples.isEmpty()) {
        return;
    }

    const QRectF rect = plotRect();
    if (rect.width() <= 1.0) {
        return;
    }

    double minFreq = 0.0;
    double maxFreq = 1.0;
    computeFreqBounds(minFreq, maxFreq);
    const double span = maxFreq - minFreq;
    if (span <= 0.0) {
        return;
    }

    const double clampedX = std::clamp(x, rect.left(), rect.right());
    const double targetFreq = minFreq + ((clampedX - rect.left()) / rect.width()) * span;

    int bestIdx = 0;
    double bestDist = std::numeric_limits<double>::infinity();
    for (int i = 0; i < m_samples.size(); ++i) {
        const double d = std::abs(m_samples[i].freqMHz - targetFreq);
        if (d < bestDist) {
            bestDist = d;
            bestIdx = i;
        }
    }

    setMarkerIndex(bestIdx);
}

void SwrChartItem::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && !m_samples.isEmpty()) {
        updateMarkerFromX(event->position().x());
        event->accept();
        return;
    }
    event->ignore();
}

void SwrChartItem::mouseMoveEvent(QMouseEvent *event) {
    if ((event->buttons() & Qt::LeftButton) && !m_samples.isEmpty()) {
        updateMarkerFromX(event->position().x());
        event->accept();
        return;
    }
    event->ignore();
}

void SwrChartItem::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        event->accept();
        return;
    }
    event->ignore();
}

void SwrChartItem::paint(QPainter *p) {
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
    const QRectF rect = plotRect();
    if (rect.width() < 24.0 || rect.height() < 24.0) {
        p->restore();
        return;
    }

    const double yMax = std::clamp(m_maxSwr, 2.0, 20.0);
    double minFreq = 0.0;
    double maxFreq = 1.0;
    computeFreqBounds(minFreq, maxFreq);
    const double freqSpan = std::max(1e-9, maxFreq - minFreq);

    auto freqToX = [&](double freq) -> double {
        return rect.left() + ((freq - minFreq) / freqSpan) * rect.width();
    };
    auto swrToY = [&](double swr) -> double {
        const double clamped = std::clamp(swr, kMinSwr, yMax);
        const double t = (clamped - kMinSwr) / (yMax - kMinSwr);
        return rect.bottom() - t * rect.height();
    };

    // Subtle plot background surface contrast
    const QColor plotBg = isLight ? withAlpha(m_foregroundColor, 0.025) : withAlpha(m_foregroundColor, 0.03);
    p->fillRect(rect, plotBg);

    // Shaded amateur band allocation highlight band
    if (m_bandLoMHz > 0.0 && m_bandHiMHz > m_bandLoMHz) {
        const double visLo = std::max(m_bandLoMHz, minFreq);
        const double visHi = std::min(m_bandHiMHz, maxFreq);
        if (visHi > visLo) {
            const double xLo = freqToX(visLo);
            const double xHi = freqToX(visHi);
            const QRectF bandRect(xLo, rect.top(), xHi - xLo, rect.height());

            const QColor bandTint = m_selectionColor.isValid() ? m_selectionColor : m_goodColor;
            p->fillRect(bandRect, withAlpha(bandTint, isLight ? 0.11 : 0.10));

            QPen edgePen(withAlpha(bandTint, isLight ? 0.38 : 0.32), 1.0);
            p->setPen(edgePen);
            if (m_bandLoMHz >= minFreq && m_bandLoMHz <= maxFreq) {
                p->drawLine(QPointF(xLo, rect.top()), QPointF(xLo, rect.bottom()));
            }
            if (m_bandHiMHz >= minFreq && m_bandHiMHz <= maxFreq) {
                p->drawLine(QPointF(xHi, rect.top()), QPointF(xHi, rect.bottom()));
            }
        }
    }

    // Build Y-axis ticks (always include 1.0, 1.5, 2.0, 3.0, 4.0, 5.0 when within yMax)
    QVector<double> yTicks;
    yTicks << 1.0 << 1.5 << 2.0;
    if (yMax <= 6.5) {
        for (int v = 3; v <= static_cast<int>(std::floor(yMax + 1e-6)); ++v) {
            yTicks << static_cast<double>(v);
        }
    } else {
        yTicks << 3.0;
        const int step = (yMax > 12.0) ? 3 : 2;
        for (int v = 4; v <= static_cast<int>(std::floor(yMax + 1e-6)); v += step) {
            yTicks << static_cast<double>(v);
        }
    }
    if (!sameDouble(yTicks.constLast(), yMax) && (yMax - yTicks.constLast()) >= 0.45) {
        yTicks << yMax;
    }

    QFont axisFont = p->font();
    axisFont.setPixelSize(10);
    axisFont.setWeight(QFont::Medium);
    p->setFont(axisFont);
    const QFontMetricsF fm(axisFont);

    // Horizontal grid & SWR reference lines + Y labels
    for (double tick : yTicks) {
        if (tick > yMax + 1e-6) {
            continue;
        }
        const double y = swrToY(tick);
        const bool is10 = sameDouble(tick, 1.0);
        const bool is15 = sameDouble(tick, 1.5);
        const bool is20 = sameDouble(tick, 2.0);
        const bool is30 = sameDouble(tick, 3.0);

        QPen gridPen;
        QColor labelColor = withAlpha(m_mutedColor, isLight ? 0.90 : 0.85);

        if (is10) {
            gridPen = QPen(withAlpha(m_mutedColor, isLight ? 0.40 : 0.35), 1.0);
        } else if (is15) {
            gridPen = QPen(withAlpha(m_goodColor, isLight ? 0.55 : 0.45), 1.0, Qt::DotLine);
            labelColor = withAlpha(m_goodColor, isLight ? 0.95 : 0.90);
        } else if (is20) {
            gridPen = QPen(withAlpha(m_warnColor, isLight ? 0.65 : 0.55), 1.1, Qt::DashLine);
            labelColor = withAlpha(m_warnColor, isLight ? 0.95 : 0.90);
        } else if (is30) {
            gridPen = QPen(withAlpha(m_badColor, isLight ? 0.52 : 0.45), 1.0, Qt::DashLine);
            labelColor = withAlpha(m_badColor, isLight ? 0.92 : 0.85);
        } else {
            gridPen = QPen(withAlpha(m_mutedColor, isLight ? 0.20 : 0.16), 1.0);
        }

        p->setPen(gridPen);
        p->drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));

        // Y-axis label
        const QString label = QString::number(tick, 'f', 1);
        const QRectF labelBox(0.0, y - fm.height() * 0.5, rect.left() - 7.0, fm.height());
        p->setPen(labelColor);
        p->drawText(labelBox, Qt::AlignRight | Qt::AlignVCenter, label);
    }

    // Plot frame border (left & bottom subtle axes, very faint top & right)
    p->setPen(QPen(withAlpha(m_mutedColor, isLight ? 0.28 : 0.22), 1.0));
    p->setBrush(Qt::NoBrush);
    p->drawRect(rect);

    // X-axis vertical grid lines & frequency labels
    const int xTickCount = std::clamp(static_cast<int>(rect.width() / 95.0), 3, 7);
    for (int i = 0; i < xTickCount; ++i) {
        const double frac = (xTickCount > 1) ? static_cast<double>(i) / (xTickCount - 1) : 0.0;
        const double freq = minFreq + frac * freqSpan;
        const double x = rect.left() + frac * rect.width();

        if (i > 0 && i < xTickCount - 1) {
            p->setPen(QPen(withAlpha(m_mutedColor, isLight ? 0.16 : 0.12), 1.0));
            p->drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
        }

        // Small tick mark on bottom axis
        p->setPen(QPen(withAlpha(m_mutedColor, isLight ? 0.45 : 0.38), 1.0));
        p->drawLine(QPointF(x, rect.bottom()), QPointF(x, rect.bottom() + 4.0));

        QString text = formatFreqMHz(freq, freqSpan);
        if (i == xTickCount - 1 && rect.width() >= 220.0) {
            text += QStringLiteral(" MHz");
        }
        const double textW = fm.horizontalAdvance(text);
        double textX = x - textW * 0.5;
        if (i == 0) {
            textX = std::max(rect.left() - 2.0, textX);
        } else if (i == xTickCount - 1) {
            textX = std::min(width() - 4.0 - textW, textX);
        }

        p->setPen(withAlpha(m_mutedColor, isLight ? 0.90 : 0.85));
        p->drawText(QRectF(textX, rect.bottom() + 5.0, textW + 2.0, fm.height()),
                    Qt::AlignLeft | Qt::AlignVCenter, text);
    }

    // Empty state
    if (m_samples.isEmpty()) {
        QFont emptyFont = p->font();
        emptyFont.setPixelSize(12);
        emptyFont.setWeight(QFont::Medium);
        p->setFont(emptyFont);
        p->setPen(withAlpha(m_mutedColor, 0.85));
        p->drawText(rect, Qt::AlignCenter, QStringLiteral("No sweep data"));
        p->restore();
        return;
    }

    // Target frequency vertical dashed line
    if (m_targetFreqMHz >= minFreq && m_targetFreqMHz <= maxFreq) {
        const double tx = freqToX(m_targetFreqMHz);
        QPen targetPen(withAlpha(m_foregroundColor, isLight ? 0.50 : 0.45), 1.1, Qt::DashLine);
        p->setPen(targetPen);
        p->drawLine(QPointF(tx, rect.top()), QPointF(tx, rect.bottom()));

        // Tiny triangle indicator at the top of the plot
        QPainterPath tri;
        tri.moveTo(tx, rect.top() + 5.0);
        tri.lineTo(tx - 4.0, rect.top());
        tri.lineTo(tx + 4.0, rect.top());
        tri.closeSubpath();
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(m_foregroundColor, isLight ? 0.65 : 0.60));
        p->drawPath(tri);
    }

    // SWR curve + subtle gradient fill clipped to plot area
    {
        p->save();
        p->setClipRect(rect.adjusted(-1.0, -1.0, 1.0, 1.0));

        QPainterPath curvePath;
        QPainterPath fillPath;
        const double firstX = freqToX(m_samples.constFirst().freqMHz);
        const double firstY = swrToY(m_samples.constFirst().swr);
        curvePath.moveTo(firstX, firstY);
        fillPath.moveTo(firstX, rect.bottom());
        fillPath.lineTo(firstX, firstY);

        for (int i = 1; i < m_samples.size(); ++i) {
            const double px = freqToX(m_samples[i].freqMHz);
            const double py = swrToY(m_samples[i].swr);
            curvePath.lineTo(px, py);
            fillPath.lineTo(px, py);
        }

        const double lastX = freqToX(m_samples.constLast().freqMHz);
        fillPath.lineTo(lastX, rect.bottom());
        fillPath.closeSubpath();

        if (m_samples.size() >= 2) {
            QLinearGradient grad(0.0, rect.top(), 0.0, rect.bottom());
            grad.setColorAt(0.0, withAlpha(m_accentColor, isLight ? 0.22 : 0.24));
            grad.setColorAt(1.0, withAlpha(m_accentColor, 0.02));
            p->setPen(Qt::NoPen);
            p->setBrush(grad);
            p->drawPath(fillPath);

            QPen curvePen(m_accentColor, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            p->setPen(curvePen);
            p->setBrush(Qt::NoBrush);
            p->drawPath(curvePath);
        } else {
            p->setPen(Qt::NoPen);
            p->setBrush(m_accentColor);
            p->drawEllipse(QPointF(firstX, firstY), 3.5, 3.5);
        }

        p->restore();
    }

    // Interactive marker cursor line & dot
    QRectF markerPillRect;
    if (m_markerIndex >= 0 && m_markerIndex < m_samples.size()) {
        const SamplePoint &mp = m_samples[m_markerIndex];
        const double mx = freqToX(mp.freqMHz);
        const double my = swrToY(mp.swr);

        // Vertical cursor line
        p->setPen(QPen(withAlpha(m_foregroundColor, isLight ? 0.45 : 0.42), 1.0));
        p->drawLine(QPointF(mx, rect.top()), QPointF(mx, rect.bottom()));

        // Glowing halo + ringed dot
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(m_accentColor, 0.26));
        p->drawEllipse(QPointF(mx, my), 9.0, 9.0);

        p->setPen(QPen(m_foregroundColor, 1.8));
        p->setBrush(m_accentColor);
        p->drawEllipse(QPointF(mx, my), 4.5, 4.5);

        // Compact readout pill near top of cursor
        QFont pillFont = p->font();
        pillFont.setPixelSize(10);
        pillFont.setWeight(QFont::DemiBold);
        p->setFont(pillFont);
        const QFontMetricsF pfm(pillFont);

        const QString readout = QStringLiteral("%1 MHz · %2:1")
                                    .arg(formatFreqMHz(mp.freqMHz, freqSpan), formatSwrValue(mp.swr));
        const double pillW = pfm.horizontalAdvance(readout) + 12.0;
        const double pillH = pfm.height() + 5.0;
        double pillX = mx + 7.0;
        if (pillX + pillW > rect.right() - 4.0) {
            pillX = mx - 7.0 - pillW;
        }
        pillX = std::clamp(pillX, rect.left() + 4.0, std::max(rect.left() + 4.0, rect.right() - 4.0 - pillW));
        const double pillY = rect.top() + 5.0;
        markerPillRect = QRectF(pillX, pillY, pillW, pillH);

        p->setPen(QPen(withAlpha(m_accentColor, 0.65), 1.0));
        p->setBrush(withAlpha(m_backgroundColor, 0.90));
        p->drawRoundedRect(markerPillRect, 4.0, 4.0);

        p->setPen(m_foregroundColor);
        p->drawText(markerPillRect, Qt::AlignCenter, readout);
    }

    // Highlighted best-dip dot & label
    if (m_bestFreqMHz >= minFreq && m_bestFreqMHz <= maxFreq && m_bestSwr >= kMinSwr) {
        const double bx = freqToX(m_bestFreqMHz);
        const double by = swrToY(m_bestSwr);

        QColor dipColor = m_goodColor;
        if (m_bestSwr > 2.5) {
            dipColor = m_badColor;
        } else if (m_bestSwr > 1.8) {
            dipColor = m_warnColor;
        }

        // Outer glow
        p->setPen(Qt::NoPen);
        p->setBrush(withAlpha(dipColor, 0.25));
        p->drawEllipse(QPointF(bx, by), 10.0, 10.0);

        // Ring + solid core
        p->setPen(QPen(m_backgroundColor, 2.0));
        p->setBrush(dipColor);
        p->drawEllipse(QPointF(bx, by), 4.8, 4.8);

        // Best-dip label pill
        QFont dipFont = p->font();
        dipFont.setPixelSize(10);
        dipFont.setWeight(QFont::DemiBold);
        p->setFont(dipFont);
        const QFontMetricsF dfm(dipFont);

        const QString dipText = QStringLiteral("DIP %1 @ %2")
                                    .arg(formatSwrValue(m_bestSwr), formatFreqMHz(m_bestFreqMHz, freqSpan));
        const double pillW = dfm.horizontalAdvance(dipText) + 12.0;
        const double pillH = dfm.height() + 4.0;

        double pillX = bx - pillW * 0.5;
        pillX = std::clamp(pillX, rect.left() + 4.0, std::max(rect.left() + 4.0, rect.right() - 4.0 - pillW));

        double pillY = by - pillH - 11.0;
        if (pillY < rect.top() + 4.0) {
            pillY = by + 11.0;
        }
        if (pillY + pillH > rect.bottom() - 4.0) {
            pillY = rect.bottom() - 4.0 - pillH;
        }

        QRectF dipRect(pillX, pillY, pillW, pillH);
        // Avoid colliding with marker readout pill
        if (!markerPillRect.isNull() && dipRect.intersects(markerPillRect)) {
            const double altY = markerPillRect.bottom() + 4.0;
            if (altY + pillH <= rect.bottom() - 4.0) {
                dipRect.moveTop(altY);
            }
        }

        p->setPen(QPen(withAlpha(dipColor, 0.70), 1.0));
        p->setBrush(withAlpha(m_backgroundColor, 0.90));
        p->drawRoundedRect(dipRect, 4.0, 4.0);

        p->setPen(dipColor);
        p->drawText(dipRect, Qt::AlignCenter, dipText);
    }

    p->restore();
}
