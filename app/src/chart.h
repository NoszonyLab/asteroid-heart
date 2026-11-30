// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickItem>
#include <QVariantMap>

// An answer of Range: a line through what was measured without a pause, dots
// for single readings, stripes where there is nothing.
class Chart : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap range READ range WRITE setRange NOTIFY rangeChanged)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY lookChanged)
    Q_PROPERTY(QColor gapColor MEMBER m_gapColor NOTIFY lookChanged)
    Q_PROPERTY(double lineWidth MEMBER m_lineWidth NOTIFY lookChanged)
    Q_PROPERTY(int low READ low NOTIFY rangeChanged)
    Q_PROPERTY(int high READ high NOTIFY rangeChanged)
    Q_PROPERTY(int count READ count NOTIFY rangeChanged)

public:
    explicit Chart(QQuickItem *parent = nullptr);

    QVariantMap range() const { return m_range; }
    void setRange(const QVariantMap &range);
    int low() const { return m_low; }
    int high() const { return m_high; }
    int count() const { return int(m_columns.size()); }

    // What is at x, at most `reach` pixels away: {time, min, avg, max}, or {gap}, or nothing
    Q_INVOKABLE QVariantMap at(double x, double reach) const;

Q_SIGNALS:
    void rangeChanged();
    void lookChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *) override;

private:
    struct Column {
        double time, min, avg, max;
        bool joined;
    };
    struct Gap {
        double from, to;
        QString why;
    };
    double x(double time) const;
    double y(double bpm) const;

    QVariantMap m_range;
    QList<Column> m_columns;
    QList<Gap> m_gaps;
    double m_from = 0, m_to = 1;
    int m_low = 40, m_high = 140;
    QColor m_color = Qt::white, m_gapColor = Qt::gray;
    double m_lineWidth = 3;
};
