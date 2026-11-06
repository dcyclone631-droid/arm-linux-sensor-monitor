#include "chartwidget.h"
#include <QPainterPath>
#include <cmath>

ChartWidget::ChartWidget(const QString &title,
                         int maxPoints,
                         QWidget *parent)
    : QFrame(parent)
    , m_title(title)
    , m_maxPoints(maxPoints)
{
    setMinimumHeight(120);

    // 背景与边框
    setStyleSheet(
        "ChartWidget {"
        "   background-color: #081126;"
        "   border: 1px solid #1e3a5f;"
        "   border-radius: 2px;"
        "}"
    );
}

int ChartWidget::addChannel(const QString &name, const QColor &color)
{
    Channel ch;
    ch.name  = name;
    ch.color = color;
    ch.data.reserve(m_maxPoints);
    m_channels.append(ch);
    return m_channels.size() - 1;
}

void ChartWidget::appendData(int channel, double value)
{
    if (channel < 0 || channel >= m_channels.size()) return;

    QVector<double> &buf = m_channels[channel].data;
    buf.append(value);
    if (buf.size() > m_maxPoints) {
        buf.remove(0);
    }

    // 自动范围
    if (m_autoRange) {
        recalcYRange();
    }

    update();   // 触发重绘
}

void ChartWidget::clear()
{
    for (Channel &ch : m_channels) {
        ch.data.clear();
    }
    if (m_autoRange) {
        m_yMin = 0.0;
        m_yMax = 100.0;
    }
    update();
}

void ChartWidget::setYRange(double min, double max, bool autoRange)
{
    m_autoRange = autoRange;
    m_yMin = min;
    m_yMax = max;
}

void ChartWidget::recalcYRange()
{
    double dataMin = 1e18;
    double dataMax = -1e18;
    bool hasData = false;

    for (const Channel &ch : m_channels) {
        for (double v : ch.data) {
            if (!std::isnan(v) && !std::isinf(v)) {
                if (v < dataMin) dataMin = v;
                if (v > dataMax) dataMax = v;
                hasData = true;
            }
        }
    }

    if (!hasData) return;

    double span = dataMax - dataMin;
    if (span < 0.001) span = 10.0;

    m_yMin = dataMin - span * 0.15;
    m_yMax = dataMax + span * 0.15;
}

void ChartWidget::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    m_plotRect = QRect(m_marginLeft, m_marginTop,
                       width() - m_marginLeft - m_marginRight,
                       height() - m_marginTop - m_marginBottom);
}

void ChartWidget::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // ---- 背景 ----
    p.fillRect(rect(), QColor("#081126"));

    // ---- 标题 ----
    p.setPen(QColor("#00e5ff"));
    p.setFont(QFont("Microsoft YaHei", 9, QFont::Bold));
    p.drawText(QRect(8, 4, width() - 16, 20), Qt::AlignLeft, m_title);

    // ---- 绘图区域 ----
    if (m_plotRect.isEmpty()) {
        m_plotRect = QRect(m_marginLeft, m_marginTop,
                           width() - m_marginLeft - m_marginRight,
                           height() - m_marginTop - m_marginBottom);
    }

    QRect pr = m_plotRect;
    if (pr.width() <= 0 || pr.height() <= 0) return;

    // ---- 网格线 ----
    p.setPen(QPen(QColor("#0f2035"), 0.5));
    int gridCount = 5;
    for (int i = 0; i <= gridCount; i++) {
        int y = pr.top() + pr.height() * i / gridCount;
        p.drawLine(pr.left(), y, pr.right(), y);
        int x = pr.left() + pr.width() * i / gridCount;
        p.drawLine(x, pr.top(), x, pr.bottom());
    }

    // ---- Y 轴刻度 ----
    p.setPen(QColor("#3a5a7a"));
    p.setFont(QFont("Consolas", 8));
    for (int i = 0; i <= gridCount; i++) {
        double val = m_yMax - (m_yMax - m_yMin) * i / gridCount;
        int y = pr.top() + pr.height() * i / gridCount;
        p.drawText(QRect(0, y - 8, m_marginLeft - 4, 16),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(val, 'f', 1));
    }

    // ---- 数据曲线 ----
    for (const Channel &ch : m_channels) {
        const QVector<double> &buf = ch.data;
        int n = buf.size();
        if (n < 2) continue;

        // 数据点映射到像素
        QPolygonF line;
        double ySpan  = m_yMax - m_yMin;
        if (ySpan < 0.001) ySpan = 1.0;

        for (int i = 0; i < n; i++) {
            double x = pr.left() + (double)i / (m_maxPoints - 1) * pr.width();
            double yNorm = (buf[i] - m_yMin) / ySpan;
            if (yNorm < 0.0) yNorm = 0.0;
            if (yNorm > 1.0) yNorm = 1.0;
            double y = pr.bottom() - yNorm * pr.height();
            line << QPointF(x, y);
        }

        // 用 QPainterPath 绘制连续曲线
        QPainterPath path;
        path.moveTo(line[0]);
        for (int i = 1; i < line.size(); i++) {
            // Catmull-Rom 风格平滑: 取控制点
            QPointF p1 = line[qMax(0, i - 1)];
            QPointF p2 = line[i];
            QPointF c1((p1.x() + p2.x()) * 0.5, p1.y());
            QPointF c2((p1.x() + p2.x()) * 0.5, p2.y());
            path.cubicTo(c1, c2, p2);
        }

        p.setPen(QPen(ch.color, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }

    // ---- 图例 ----
    int legendX = pr.right() - 10;
    int legendY = pr.top() + 4;
    p.setFont(QFont("Microsoft YaHei", 8));
    for (const Channel &ch : m_channels) {
        int textW = p.fontMetrics().width(ch.name) + 20;
        legendX -= textW;
        if (legendX < pr.left() + 4) break;

        p.setPen(QPen(ch.color, 2));
        p.drawLine(legendX, legendY + 8, legendX + 12, legendY + 8);

        p.setPen(QColor("#5a7a9a"));
        p.drawText(QRect(legendX + 15, legendY, textW - 15, 16),
                   Qt::AlignLeft, ch.name);
    }

    // 边框
    p.setPen(QPen(QColor("#1e3a5f"), 1));
    p.drawRoundedRect(pr.adjusted(-1, -1, 0, 0), 2, 2);
}
