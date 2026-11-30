// SPDX-License-Identifier: GPL-3.0-or-later
#include "chart.h"

#include <QJSValue>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>

#include <algorithm>
#include <cmath>

namespace {

// Arrays of JavaScript arrive as they are
QVariantList list(const QVariant &v)
{
    return v.metaType() == QMetaType::fromType<QJSValue>() ? v.value<QJSValue>().toVariant().toList() : v.toList();
}

struct Triangles {
    QList<QPointF> points;

    void quad(const QPointF &a, const QPointF &b, const QPointF &c, const QPointF &d)
    {
        points << a << b << c << c << b << d;
    }
    void rectangle(const QRectF &r)
    {
        quad(r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight());
    }
    void line(const QPointF &a, const QPointF &b, double width)
    {
        const QPointF d = b - a;
        const double length = std::hypot(d.x(), d.y());
        if (length <= 0)
            return;
        const QPointF n(-d.y() / length * width / 2, d.x() / length * width / 2);
        quad(a + n, a - n, b + n, b - n);
    }
    void dot(const QPointF &c, double radius)
    {
        const int n = 10;
        for (int i = 0; i < n; i++)
            points << c << c + QPointF(std::cos(i * 2 * M_PI / n), std::sin(i * 2 * M_PI / n)) * radius
                   << c + QPointF(std::cos((i + 1) * 2 * M_PI / n), std::sin((i + 1) * 2 * M_PI / n)) * radius;
    }
};

void fill(QSGNode *parent, int index, const Triangles &t, const QColor &color)
{
    auto *node = static_cast<QSGGeometryNode *>(parent->childAtIndex(index));
    if (!node) {
        node = new QSGGeometryNode;
        auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 0);
        g->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(g);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGFlatColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
        parent->appendChildNode(node);
    }
    static_cast<QSGFlatColorMaterial *>(node->material())->setColor(color);
    node->geometry()->allocate(int(t.points.size()));
    auto *v = node->geometry()->vertexDataAsPoint2D();
    for (const QPointF &p : t.points)
        (v++)->set(float(p.x()), float(p.y()));
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
}

} // namespace

Chart::Chart(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    connect(this, &Chart::rangeChanged, this, &QQuickItem::update);
    connect(this, &Chart::lookChanged, this, &QQuickItem::update);
}

void Chart::setRange(const QVariantMap &range)
{
    m_range = range;
    m_columns.clear();
    m_gaps.clear();
    m_from = range.value(QStringLiteral("from")).toDouble();
    m_to = std::max(range.value(QStringLiteral("to")).toDouble(), m_from + 1);
    const double size = range.value(QStringLiteral("size")).toDouble();
    double low = 300, high = 0;
    const QVariantList points = list(range.value(QStringLiteral("points")));
    for (const QVariant &p : points) {
        const QVariantList v = list(p);
        if (v.size() < 5)
            continue;
        m_columns << Column{ m_from + (v[0].toDouble() + 0.5) * size, v[1].toDouble(), v[2].toDouble(), v[3].toDouble(),
                             v[4].toInt() != 0 };
        low = std::min(low, v[1].toDouble());
        high = std::max(high, v[3].toDouble());
    }
    const QVariantList gaps = list(range.value(QStringLiteral("gaps")));
    for (const QVariant &g : gaps) {
        const QVariantList v = list(g);
        if (v.size() >= 3)
            m_gaps << Gap{ v[0].toDouble(), v[1].toDouble(), v[2].toString() };
    }
    if (m_columns.isEmpty()) {
        m_low = 40;
        m_high = 140;
    } else {
        // Tens around it, and not so near that noise is a mountain
        m_low = std::max(0, int(std::floor((low - 2) / 10)) * 10);
        m_high = std::max(m_low + 40, int(std::ceil((high + 2) / 10)) * 10);
    }
    Q_EMIT rangeChanged();
}

double Chart::x(double time) const
{
    return (time - m_from) / (m_to - m_from) * width();
}

double Chart::y(double bpm) const
{
    return height() * (1 - (bpm - m_low) / (m_high - m_low));
}

QVariantMap Chart::at(double px, double reach) const
{
    const Column *best = nullptr;
    for (const Column &c : m_columns)
        if (std::fabs(x(c.time) - px) <= reach && (!best || std::fabs(x(c.time) - px) < std::fabs(x(best->time) - px)))
            best = &c;
    if (best)
        return { { QStringLiteral("time"), best->time },
                 { QStringLiteral("min"), best->min },
                 { QStringLiteral("avg"), best->avg },
                 { QStringLiteral("max"), best->max },
                 { QStringLiteral("x"), x(best->time) } };
    const double t = m_from + px / std::max(width(), 1.0) * (m_to - m_from);
    for (const Gap &g : m_gaps)
        if (t >= g.from && t < g.to)
            return { { QStringLiteral("gap"), g.why },
                     { QStringLiteral("from"), g.from },
                     { QStringLiteral("to"), g.to },
                     { QStringLiteral("x"), px } };
    return {};
}

QSGNode *Chart::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QSGNode *node = old ? old : new QSGNode;
    Triangles gaps, band, line;

    const double pitch = std::max(4.0, width() / 60);
    for (const Gap &g : m_gaps) {
        const double a = std::clamp(x(g.from), 0.0, width()), b = std::clamp(x(g.to), 0.0, width());
        // The stripes of neighbours fit to each other
        for (double s = std::floor(a / pitch) * pitch; s < b; s += pitch) {
            const double l = std::max(s, a), r = std::min(s + pitch / 2, b);
            if (r > l)
                gaps.rectangle({ l, 0, r - l, height() });
        }
    }
    const double least = std::max(1.0, m_lineWidth);
    for (qsizetype i = 0; i < m_columns.size(); i++) {
        const Column &c = m_columns[i];
        const QPointF p(x(c.time), y(c.avg));
        const bool next = i + 1 < m_columns.size() && m_columns[i + 1].joined;
        if (c.joined && i > 0) {
            const Column &o = m_columns[i - 1];
            const QPointF q(x(o.time), y(o.avg));
            line.line(q, p, m_lineWidth);
            band.quad({ q.x(), y(o.max) }, { p.x(), y(c.max) }, { q.x(), y(o.min) }, { p.x(), y(c.min) });
            if (next)
                line.dot(p, m_lineWidth / 2);
        }
        if (!c.joined && !next) {
            line.dot(p, m_lineWidth * 0.9);
            if (c.max - c.min > 2)
                band.rectangle({ p.x() - least / 2, y(c.max), least, y(c.min) - y(c.max) });
        }
    }
    QColor faint = m_color;
    faint.setAlphaF(0.35f);
    fill(node, 0, gaps, m_gapColor);
    fill(node, 1, band, faint);
    fill(node, 2, line, m_color);
    return node;
}
