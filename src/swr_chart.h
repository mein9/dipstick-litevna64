#pragma once

#include <QColor>
#include <QQuickPaintedItem>
#include <QVariantList>
#include <QVector>

class QMouseEvent;
class QPainter;

class SwrChartItem : public QQuickPaintedItem {
    Q_OBJECT

    Q_PROPERTY(QVariantList points READ points WRITE setPoints NOTIFY pointsChanged)
    Q_PROPERTY(double bandLoMHz READ bandLoMHz WRITE setBandLoMHz NOTIFY bandLoMHzChanged)
    Q_PROPERTY(double bandHiMHz READ bandHiMHz WRITE setBandHiMHz NOTIFY bandHiMHzChanged)
    Q_PROPERTY(double targetFreqMHz READ targetFreqMHz WRITE setTargetFreqMHz NOTIFY targetFreqMHzChanged)
    Q_PROPERTY(double bestFreqMHz READ bestFreqMHz WRITE setBestFreqMHz NOTIFY bestFreqMHzChanged)
    Q_PROPERTY(double bestSwr READ bestSwr WRITE setBestSwr NOTIFY bestSwrChanged)
    Q_PROPERTY(int markerIndex READ markerIndex WRITE setMarkerIndex NOTIFY markerIndexChanged)
    Q_PROPERTY(double maxSwr READ maxSwr WRITE setMaxSwr NOTIFY maxSwrChanged)

    Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY backgroundColorChanged)
    Q_PROPERTY(QColor foregroundColor READ foregroundColor WRITE setForegroundColor NOTIFY foregroundColorChanged)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY accentColorChanged)
    Q_PROPERTY(QColor mutedColor READ mutedColor WRITE setMutedColor NOTIFY mutedColorChanged)
    Q_PROPERTY(QColor goodColor READ goodColor WRITE setGoodColor NOTIFY goodColorChanged)
    Q_PROPERTY(QColor warnColor READ warnColor WRITE setWarnColor NOTIFY warnColorChanged)
    Q_PROPERTY(QColor badColor READ badColor WRITE setBadColor NOTIFY badColorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY selectionColorChanged)

public:
    explicit SwrChartItem(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;

    QVariantList points() const { return m_points; }
    void setPoints(const QVariantList &points);

    double bandLoMHz() const { return m_bandLoMHz; }
    void setBandLoMHz(double freq);

    double bandHiMHz() const { return m_bandHiMHz; }
    void setBandHiMHz(double freq);

    double targetFreqMHz() const { return m_targetFreqMHz; }
    void setTargetFreqMHz(double freq);

    double bestFreqMHz() const { return m_bestFreqMHz; }
    void setBestFreqMHz(double freq);

    double bestSwr() const { return m_bestSwr; }
    void setBestSwr(double swr);

    int markerIndex() const { return m_markerIndex; }
    void setMarkerIndex(int index);

    double maxSwr() const { return m_maxSwr; }
    void setMaxSwr(double maxSwr);

    QColor backgroundColor() const { return m_backgroundColor; }
    void setBackgroundColor(const QColor &color);

    QColor foregroundColor() const { return m_foregroundColor; }
    void setForegroundColor(const QColor &color);

    QColor accentColor() const { return m_accentColor; }
    void setAccentColor(const QColor &color);

    QColor mutedColor() const { return m_mutedColor; }
    void setMutedColor(const QColor &color);

    QColor goodColor() const { return m_goodColor; }
    void setGoodColor(const QColor &color);

    QColor warnColor() const { return m_warnColor; }
    void setWarnColor(const QColor &color);

    QColor badColor() const { return m_badColor; }
    void setBadColor(const QColor &color);

    QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor &color);

signals:
    void pointsChanged();
    void bandLoMHzChanged();
    void bandHiMHzChanged();
    void targetFreqMHzChanged();
    void bestFreqMHzChanged();
    void bestSwrChanged();
    void markerIndexChanged();
    void maxSwrChanged();

    void backgroundColorChanged();
    void foregroundColorChanged();
    void accentColorChanged();
    void mutedColorChanged();
    void goodColorChanged();
    void warnColorChanged();
    void badColorChanged();
    void selectionColorChanged();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    struct SamplePoint {
        double freqMHz = 0.0;
        double swr = 1.0;
        double re = 0.0;
        double im = 0.0;
    };

    QRectF plotRect() const;
    void computeFreqBounds(double &minFreq, double &maxFreq) const;
    void updateMarkerFromX(double x);

    QVariantList m_points;
    QVector<SamplePoint> m_samples;

    double m_bandLoMHz = 0.0;
    double m_bandHiMHz = 0.0;
    double m_targetFreqMHz = 0.0;
    double m_bestFreqMHz = 0.0;
    double m_bestSwr = 0.0;
    int m_markerIndex = -1;
    double m_maxSwr = 5.0;

    QColor m_backgroundColor = QColor(QStringLiteral("#181A1F"));
    QColor m_foregroundColor = QColor(QStringLiteral("#E6EAF0"));
    QColor m_accentColor = QColor(QStringLiteral("#38BDF8"));
    QColor m_mutedColor = QColor(QStringLiteral("#8B949E"));
    QColor m_goodColor = QColor(QStringLiteral("#34D399"));
    QColor m_warnColor = QColor(QStringLiteral("#FBBF24"));
    QColor m_badColor = QColor(QStringLiteral("#F87171"));
    QColor m_selectionColor = QColor(QStringLiteral("#38BDF8"));
};
