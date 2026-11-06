#ifndef CHARTWIDGET_H
#define CHARTWIDGET_H

#include <QFrame>
#include <QVector>
#include <QColor>
#include <QPair>
#include <QPainter>
#include <QPaintEvent>

/**
 * 实时曲线图控件 — 使用 QPainter 绘制，不需要 QtCharts 模块
 *
 * 支持多通道（多条曲线），环形缓冲区存储最近数据点
 */
class ChartWidget : public QFrame
{
    Q_OBJECT

public:
    struct Channel
    {
        QString name;
        QColor  color;
        QVector<double> data;   // 环形缓冲
    };

    explicit ChartWidget(const QString &title,
                         int maxPoints,
                         QWidget *parent = nullptr);

    /** 添加一个通道，返回通道索引 */
    int  addChannel(const QString &name, const QColor &color);

    /** 追加一个数据点 */
    void appendData(int channel, double value);

    /** 清空所有通道数据 */
    void clear();

    /** 设置 Y 轴范围 (默认自动计算) */
    void setYRange(double min, double max, bool autoRange = false);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void recalcYRange();

    QString m_title;
    int     m_maxPoints;
    QVector<Channel> m_channels;

    // Y 轴范围
    bool   m_autoRange = true;
    double m_yMin = 0.0;
    double m_yMax = 100.0;

    // 边距
    int m_marginLeft   = 50;
    int m_marginRight  = 12;
    int m_marginTop    = 28;
    int m_marginBottom = 24;

    // 缓存边距
    QRect m_plotRect;
};

#endif // CHARTWIDGET_H
