#pragma once

#include <QColor>
#include <QQuickPaintedItem>
#include <QVariantList>
#include <QVector>

class QMouseEvent;
class QPainter;

class SmithChartItem : public QQuickPaintedItem {
    Q_OBJECT

    Q_PROPERTY(QVariantList points READ points WRITE setPoints NOTIFY pointsChanged)
    Q_PROPERTY(int markerIndex READ markerIndex WRITE setMarkerIndex NOTIFY markerIndexChanged)
    Q_PROPERTY(int bestIndex READ bestIndex WRITE setBestIndex NOTIFY bestIndexChanged)
    Q_PROPERTY(double targetFreqMHz READ targetFreqMHz WRITE setTargetFreqMHz NOTIFY targetFreqMHzChanged)

    Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY backgroundColorChanged)
    Q_PROPERTY(QColor foregroundColor READ foregroundColor WRITE setForegroundColor NOTIFY foregroundColorChanged)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY accentColorChanged)
    Q_PROPERTY(QColor mutedColor READ mutedColor WRITE setMutedColor NOTIFY mutedColorChanged)
    Q_PROPERTY(QColor goodColor READ goodColor WRITE setGoodColor NOTIFY goodColorChanged)
    Q_PROPERTY(QColor warnColor READ warnColor WRITE setWarnColor NOTIFY warnColorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY selectionColorChanged)

public:
    explicit SmithChartItem(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;

    QVariantList points() const { return m_points; }
    void setPoints(const QVariantList &points);

    int markerIndex() const { return m_markerIndex; }
    void setMarkerIndex(int index);

    int bestIndex() const { return m_bestIndex; }
    void setBestIndex(int index);

    double targetFreqMHz() const { return m_targetFreqMHz; }
    void setTargetFreqMHz(double freq);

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

    QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor &color);

signals:
    void pointsChanged();
    void markerIndexChanged();
    void bestIndexChanged();
    void targetFreqMHzChanged();

    void backgroundColorChanged();
    void foregroundColorChanged();
    void accentColorChanged();
    void mutedColorChanged();
    void goodColorChanged();
    void warnColorChanged();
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

    void chartGeometry(QPointF &center, double &radius) const;
    QPointF gammaToScreen(double re, double im, const QPointF &center, double radius) const;
    void updateMarkerFromPos(const QPointF &pos);

    QVariantList m_points;
    QVector<SamplePoint> m_samples;

    int m_markerIndex = -1;
    int m_bestIndex = -1;
    double m_targetFreqMHz = 0.0;

    QColor m_backgroundColor = QColor(QStringLiteral("#181A1F"));
    QColor m_foregroundColor = QColor(QStringLiteral("#E6EAF0"));
    QColor m_accentColor = QColor(QStringLiteral("#38BDF8"));
    QColor m_mutedColor = QColor(QStringLiteral("#8B949E"));
    QColor m_goodColor = QColor(QStringLiteral("#34D399"));
    QColor m_warnColor = QColor(QStringLiteral("#FBBF24"));
    QColor m_selectionColor = QColor(QStringLiteral("#38BDF8"));
};
