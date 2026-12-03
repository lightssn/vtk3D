#include "AnalysisBar.h"
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QFrame>
#include <QDoubleSpinBox>

AnalysisBar::AnalysisBar(QWidget *parent) : QWidget(parent) {
    setObjectName("analysisBar");
    setAttribute(Qt::WA_StyledBackground, true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(6);
    auto *tools = new QHBoxLayout;
    tools->setSpacing(6);
    auto *group = new QButtonGroup(this);
    group->setObjectName("measurementTools");
    const QString names[] = {tr("定位"), tr("测距"), tr("面积"), tr("魔术棒")};
    const QString hints[] = {tr("左键定位；已有测量点可拖动"), tr("依次点击两点；端点可拖动"),
                              tr("依次点选，右键或 Enter 闭合；顶点可拖动"),
                              tr("点击像素，选择点击灰度 ± 容差内的连通区域")};
    for (int i = 0; i < 4; ++i) {
        auto *button = new QPushButton(names[i], this);
        button->setObjectName("measurementMode");
        button->setCheckable(true);
        button->setMinimumWidth(54);
        button->setToolTip(hints[i]);
        group->addButton(button, i);
        button->setChecked(i == 0);
        tools->addWidget(button);
    }
    connect(group, &QButtonGroup::idClicked, this, &AnalysisBar::toolChanged);
    auto *undo = new QPushButton(tr("撤销"), this);
    auto *clear = new QPushButton(tr("清除测量"), this);
    for (auto *button : {undo, clear}) {
        button->setObjectName("measurementEdit");
        button->setMinimumWidth(54);
        tools->addWidget(button);
    }
    undo->setToolTip(tr("撤销最后操作视图的选点或本层最近一条测量"));
    connect(undo, &QPushButton::clicked, this, &AnalysisBar::undoRequested);
    connect(clear, &QPushButton::clicked, this, &AnalysisBar::clearRequested);
    auto *threshold = new QWidget(this);
    auto *thresholdLayout = new QHBoxLayout(threshold);
    thresholdLayout->setContentsMargins(0, 0, 0, 0);
    thresholdLayout->setSpacing(5);
    auto *thresholdLabel = new QLabel(tr("阈值"), threshold);
    auto *tolerance = new QDoubleSpinBox(threshold);
    tolerance->setObjectName("wandTolerance");
    tolerance->setRange(0, 1000000);
    tolerance->setDecimals(1);
    tolerance->setSingleStep(5);
    tolerance->setValue(50);
    tolerance->setFixedWidth(106);
    tolerance->setFixedHeight(34);
    thresholdLabel->setBuddy(tolerance);
    thresholdLayout->addWidget(thresholdLabel);
    thresholdLayout->addWidget(tolerance);
    tolerance->setToolTip(tr("与点击像素的最大灰度差；修改后用于下一次点击，0 表示完全相同灰度"));
    threshold->hide();
    tools->addWidget(threshold);
    connect(group, &QButtonGroup::idClicked, this, [threshold](int tool) { threshold->setVisible(tool == 3); });
    connect(tolerance, &QDoubleSpinBox::valueChanged, this, &AnalysisBar::wandToleranceChanged);
    auto *separator = new QFrame(this);
    separator->setFrameShape(QFrame::VLine);
    separator->setObjectName("analysisSeparator");
    tools->addWidget(separator);
    auto *readouts = new QVBoxLayout;
    readouts->setSpacing(3);
    m_hint = new QLabel(tr("左键定位；测量点可拖动"), this);
    m_hint->setObjectName("measurementHint");
    m_hint->setWordWrap(true);
    readouts->addWidget(m_hint);

    auto readout = [this](const QString &text, const char *name) {
        auto *label = new QLabel(text, this);
        label->setObjectName(name);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        label->setMinimumWidth(0);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        return label;
    };
    m_coordinates = readout(tr("点击切片查看坐标与原图灰度"), "coordinateReadout");
    m_coordinates->setToolTip(tr("索引通过物理坐标对应；单位按输入几何解释为 mm，灰度不自动标作 HU。"));
    readouts->addWidget(m_coordinates);

    tools->addLayout(readouts, 1);
    layout->addLayout(tools);
}
void AnalysisBar::setCoordinates(const QString &text) {
    QString compact = text;
    compact.replace("\n", " · ");
    m_coordinates->setText(compact);
}
void AnalysisBar::setMeasurementHint(const QString &text) { m_hint->setText(text); }
