#include "MainWindow.h"
#include "ThemeManager.h"
#include "foundation/Logger.h"
#include "foundation/Settings.h"
#include <QAction>
#include "ui/FourViewer.h"
#include "ui/ParameterPanel.h"
#include "ui/AnalysisBar.h"
#include <QVBoxLayout>
#include "algorithms/ImagingAlgorithms.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTimer>
#include <QCloseEvent>

namespace {
// 每种操作只保存目录，取消选择时沿用原位置。
QString selectPath(QWidget *parent, const QString &key, const QString &title,
                   const QString &filter = {}, const QString &defaultName = {}) {
    const QString setting = QStringLiteral("dialogs/") + key;
    Settings settings;
    QString folder = settings.value(setting).toString();
    if (folder.isEmpty() || !QDir(folder).exists())
        folder = (key == "image" || key == "dicom") ? QDir("data").absolutePath() : QDir::currentPath();

    QString path;
    if (filter.isEmpty())
        path = QFileDialog::getExistingDirectory(parent, title, folder);
    else if (defaultName.isEmpty())
        path = QFileDialog::getOpenFileName(parent, title, folder, filter);
    else
        path = QFileDialog::getSaveFileName(parent, title, QDir(folder).filePath(defaultName), filter);

    if (!path.isEmpty())
        settings.setValue(setting, filter.isEmpty() ? path : QFileInfo(path).absolutePath());
    return path;
}

QString chooseDicomSeries(QWidget *parent, const QList<DicomSeriesInfo> &series) {
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("选择序列"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *filter = new QCheckBox(QObject::tr("仅显示体数据"), &dialog);
    filter->setObjectName("dicomVolumeOnly");
    filter->setChecked(true);
    auto *options = new QComboBox(&dialog);
    options->setObjectName("dicomSeriesOptions");
    auto *empty = new QLabel(QObject::tr("没有符合条件的序列。取消勾选可查看全部。"), &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(filter);
    layout->addWidget(options);
    layout->addWidget(empty);
    layout->addWidget(buttons);
    auto refresh = [&] {
        const auto selected = options->currentData().toString();
        options->clear();
        for (const auto &entry : series) {
            if (filter->isChecked() && !entry.isVolume) continue;
            const auto title = entry.description.isEmpty() ? entry.uid : entry.description;
            options->addItem(QObject::tr("%1 · %2 个文件").arg(title).arg(entry.imageCount), entry.uid);
        }
        const int index = options->findData(selected);
        if (index >= 0) options->setCurrentIndex(index);
        const bool hasOptions = options->count() > 0;
        options->setEnabled(hasOptions);
        empty->setVisible(!hasOptions);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(hasOptions);
    };
    QObject::connect(filter, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    refresh();
    return dialog.exec() == QDialog::Accepted ? options->currentData().toString() : QString{};
}
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), m_theme(new ThemeManager(this)) {
    auto *root = new QWidget(this);
    auto *layout = new QHBoxLayout(root);
    m_parameters = new ParameterPanel(root);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);
    auto *scroll = new QScrollArea(root);
    scroll->setObjectName("sidebarScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(304);
    scroll->setWidget(m_parameters);
    m_viewer = new FourViewer(root);
    // 两栏独立纵向布局，左菜单紧接滚动区，不受右侧信息栏高度影响。
    auto *left = new QWidget(root);
    left->setFixedWidth(304);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);
    auto *menus = new QMenuBar(left);
    menus->setNativeMenuBar(false);
    leftLayout->addWidget(menus);
    leftLayout->addWidget(scroll, 1);
    auto *right = new QWidget(root);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(12);
    m_analysis = new AnalysisBar(right);
    rightLayout->addWidget(m_analysis);
    rightLayout->addWidget(m_viewer, 1);
    layout->addWidget(left);
    layout->addWidget(right, 1);
    setCentralWidget(root);
    resize(1500, 920);
    setMinimumSize(1120, 720);
    setWindowTitle(tr("vtk3D · ITK / VTK 工作站"));
    m_status = new QLabel(tr("就绪"), this);
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setFixedWidth(190);
    m_progress->setTextVisible(false);
    statusBar()->addWidget(m_status, 1);
    statusBar()->addPermanentWidget(m_progress);
    m_progress->hide();
    auto *file = menus->addMenu(tr("文件"));
    auto *importAction = file->addAction(tr("导入影像…"), this, [this] {
        if (m_tasks.busy()) return;
        const auto path = selectPath(this, "image", tr("导入影像"),
                                     tr("影像 (*.mhd *.mha *.nrrd *.nhdr *.nii *.nii.gz);;所有文件 (*)"));
        if (!path.isEmpty())
            importPath(path);
    });
    connect(m_parameters, &ParameterPanel::importRequested, importAction, &QAction::trigger);
    file->addAction(tr("导入 DICOM 目录…"), this, [this] {
        if (m_tasks.busy()) return;
        const auto path = selectPath(this, "dicom", tr("DICOM 目录"));
        if (!path.isEmpty())
            importPath(path);
    });
    auto *clearAction = file->addAction(tr("清空当前数据"), this, [this] {
        if (!hasData() || m_tasks.busy()) return;
        m_displayImage = nullptr;
        m_displayLabels = nullptr;
        m_project.replace({});
    });
    clearAction->setObjectName("clearData");
    clearAction->setEnabled(false);
    connect(&m_project, &ProjectService::changed, this, [this, clearAction] {
        clearAction->setEnabled(hasData() && !m_tasks.busy());
    });
    connect(&m_tasks, &TaskManager::started, clearAction, [clearAction] { clearAction->setEnabled(false); });
    connect(&m_tasks, &TaskManager::idle, this, [this, clearAction] { clearAction->setEnabled(hasData()); });
    file->addSeparator();
    file->addAction(tr("打开项目…"), this, &MainWindow::openProject);
    file->addAction(tr("保存项目…"), this, &MainWindow::saveProject);
    file->addAction(tr("导出皮肤模型…"), this, [this] { exportSurface(true); });
    file->addAction(tr("导出骨骼模型…"), this, [this] { exportSurface(false); });
    file->addAction(tr("导出分割标签…"), this, [this] {
        if (!hasData() || m_tasks.busy())
            return;
        if (!m_project.data().segmentation.image) {
            m_status->setText(tr("请先应用处理与重建，生成分割标签"));
            return;
        }
        const auto path = selectPath(this, "labels", tr("导出标签"),
                                     tr("标签影像 (*.mha *.nii.gz *.nrrd)"), "labels.mha");
        if (path.isEmpty())
            return;
        const auto snapshot = m_project.data().segmentation;
        m_tasks.submit(tr("导出标签"), [this, snapshot, path](const Task &task) {
            m_export.segmentation(snapshot, path, task);
        });
    });
    file->addAction(tr("退出"), this, &QWidget::close);
    auto *processing = menus->addMenu(tr("处理"));
    processing->addAction(tr("应用参数并重建"), this, &MainWindow::process);
    processing->addAction(tr("配准移动影像至当前 CT（平移）…"), this, &MainWindow::registerVolume);
    processing->addAction(tr("取消当前和待执行任务"), &m_tasks, &TaskManager::cancel);
    auto *view = menus->addMenu(tr("视图"));
    view->addAction(tr("重置视图"), m_viewer, &FourViewer::resetCameras);
    auto *themeAction = view->addAction(tr("切换主题"), this, [this] {
        m_theme->apply(qApp, m_theme->theme() == ThemeManager::Theme::Dark ? ThemeManager::Theme::Light
                                                                           : ThemeManager::Theme::Dark);
    });
    connect(m_parameters, &ParameterPanel::themeRequested, themeAction, &QAction::trigger);
    connect(m_parameters, &ParameterPanel::resetRequested, m_viewer, &FourViewer::resetCameras);
    connect(m_theme, &ThemeManager::themeChanged, m_viewer, &FourViewer::setDarkTheme);
    m_theme->apply(qApp, m_theme->theme());
    connect(m_parameters, &ParameterPanel::processRequested, this, &MainWindow::process);
    connect(m_parameters, &ParameterPanel::cancelRequested, &m_tasks, &TaskManager::cancel);
    connect(m_analysis, &AnalysisBar::toolChanged, m_viewer, &FourViewer::setTool);
    connect(m_analysis, &AnalysisBar::undoRequested, m_viewer, &FourViewer::undoMeasurement);
    connect(m_analysis, &AnalysisBar::clearRequested, m_viewer, &FourViewer::clearMeasurements);
    connect(m_analysis, &AnalysisBar::wandToleranceChanged, m_viewer, &FourViewer::setWandTolerance);
    connect(m_parameters, &ParameterPanel::overlayChanged, m_viewer, &FourViewer::setOverlay);
    connect(m_viewer, &FourViewer::coordinatesChanged, m_analysis, &AnalysisBar::setCoordinates);
    connect(m_viewer, &FourViewer::measurementHintChanged, m_analysis, &AnalysisBar::setMeasurementHint);
    connect(m_parameters, &ParameterPanel::visibilityChanged, this, [this](int i, bool v) {
        if (i)
            m_viewer->setBoneVisible(v);
        else
            m_viewer->setSkinVisible(v);
    });
    connect(m_parameters, &ParameterPanel::opacityChanged, this, [this](int i, int v) {
        if (i)
            m_viewer->setBoneOpacity(v);
        else
            m_viewer->setSkinOpacity(v);
    });
    connect(&m_project, &ProjectService::changed, this, &MainWindow::showProject);
    connect(&m_tasks, &TaskManager::started, this, [this](const QString &text) {
        m_parameters->setBusy(true);
        m_status->setText(text);
        m_progress->setValue(0);
        m_progress->show();
    });
    connect(&m_tasks, &TaskManager::progress, this, [this](int v, const QString &text) {
        m_progress->setValue(v);
        m_status->setText(text);
    });
    connect(&m_tasks, &TaskManager::finished, this, [this](const QString &text) {
        m_progress->setValue(100);
        m_progress->hide();
        m_status->setText(text);
    });
    connect(&m_tasks, &TaskManager::failed, this, [this](const QString &text) {
        m_progress->hide();
        Logger::error(text);
        m_status->setText(text);
        emit taskFailed(text);
        if (!qApp->property("smokeTest").toBool())
            QMessageBox::critical(this, tr("任务失败"), text);
    });
    connect(&m_tasks, &TaskManager::idle, this, [this] {
        m_parameters->setBusy(false);
        if (m_closePending) QTimer::singleShot(0, this, &QWidget::close);
    });
}
MainWindow::~MainWindow() {
    m_tasks.cancel();
}
void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_tasks.busy()) {
        m_closePending = true;
        m_tasks.cancel();
        m_status->setText(tr("正在取消任务，完成清理后关闭…"));
        event->ignore();
        return;
    }
    event->accept();
}
void MainWindow::importPath(const QString &path) {
    if (m_tasks.busy()) {
        m_status->setText(tr("请等待任务完成，或先取消任务"));
        return;
    }
    auto result = std::make_shared<ProjectData>();
    auto display = std::make_shared<vtkSmartPointer<vtkImageData>>();
    if (QFileInfo(path).isDir()) {
        auto series = std::make_shared<QList<DicomSeriesInfo>>();
        m_tasks.submit(
            tr("扫描 DICOM"),
            [this, path, series](const Task &task) {
                *series = m_import.series(path, task);
            },
            [this, path, series] {
                if (series->isEmpty()) {
                    throw std::runtime_error("No DICOM series found");
                }
                const auto uid = series->size() == 1 && series->front().isVolume
                    ? series->front().uid : chooseDicomSeries(this, *series);
                if (uid.isEmpty())
                    return;
                auto snapshot = std::make_shared<ProjectData>();
                auto display = std::make_shared<vtkSmartPointer<vtkImageData>>();
                m_tasks.submit(
                    tr("导入 DICOM"),
                    [this, path, uid, snapshot, display](const Task &task) {
                        *snapshot = m_import.import(path, uid, task);
                        *display = m_processing.displayImage(snapshot->volume, task);
                    },
                    [this, snapshot, display] {
                        m_displayImage = *display;
                        m_displayLabels = nullptr;
                        m_project.replace(*snapshot);
                        emit dataReady();
                    });
            });
        return;
    }
    m_tasks.submit(
        tr("导入影像"),
        [this, path, result, display](const Task &task) {
            *result = m_import.import(path, {}, task);
            *display = m_processing.displayImage(result->volume, task);
        },
        [this, result, display] {
            m_displayImage = *display;
            m_displayLabels = nullptr;
            m_project.replace(*result);
            emit dataReady();
        });
}
void MainWindow::process() {
    if (!hasData() || m_tasks.busy())
        return;
    const auto source = m_project.data();
    const auto pre = m_parameters->preprocessing();
    const auto seg = m_parameters->segmentation();
    const auto surface = m_parameters->surfaceProcessing();
    const auto skin = m_parameters->skinThreshold(), bone = m_parameters->boneThreshold();
    auto result = std::make_shared<ProjectData>();
    auto labels = std::make_shared<vtkSmartPointer<vtkImageData>>();
    const auto display = m_displayImage;
    m_tasks.submit(
        tr("处理与重建"),
        [this, source, pre, seg, surface, skin, bone, result, labels, display](const Task &task) {
            *result = m_processing.process(source, skin, bone, pre, seg, surface, task);
            *labels = ImageBridge::labelsForDisplay(result->segmentation, display, task);
        },
        [this, result, labels] {
            m_displayLabels = *labels;
            m_project.replace(*result);
            emit dataReady();
        });
}
void MainWindow::showProject() {
    const auto &p = m_project.data();
    if (!p.volume.image) {
        m_viewer->clearData();
        m_parameters->setVolumeInfo({}, {});
        m_parameters->setStatistics({});
        m_analysis->setCoordinates(tr("点击切片查看坐标与原图灰度"));
        m_status->setText(tr("已清空当前数据"));
        return;
    }
    m_viewer->setData(m_displayImage, p.skin.mesh, p.bone.mesh, p.volume, m_displayLabels);
    m_parameters->setStatistics(p.statistics);
    const auto g = p.volume.geometry();
    m_parameters->setVolumeInfo(
        p.volume.source,
        QString("%1 × %2 × %3").arg(g.dimensions[0]).arg(g.dimensions[1]).arg(g.dimensions[2]));
    m_status->setText(QString("%1 · %2 × %3 × %4")
                          .arg(p.volume.source)
                          .arg(g.dimensions[0])
                          .arg(g.dimensions[1])
                          .arg(g.dimensions[2]));
}
void MainWindow::exportSurface(bool skin) {
    if (!hasData() || m_tasks.busy())
        return;
    const auto snapshot = skin ? m_project.data().skin : m_project.data().bone;
    if (!snapshot.mesh || !snapshot.mesh->GetNumberOfCells()) {
        m_status->setText(tr("尚无可导出的表面，请检查阈值并应用处理与重建"));
        return;
    }
    const auto path = selectPath(this, "surface", tr("导出表面"),
                                 tr("模型 (*.stl *.vtp *.obj *.ply)"), skin ? "skin.stl" : "bone.stl");
    if (path.isEmpty())
        return;
    m_tasks.submit(tr("导出模型"),
                   [this, snapshot, path](const Task &task) { m_export.surface(snapshot, path, task); });
}
void MainWindow::registerVolume() {
    if (!hasData() || m_tasks.busy())
        return;
    const auto path = selectPath(this, "registration", tr("选择同模态移动 CT"),
                                 tr("影像 (*.mhd *.mha *.nrrd *.nii *.nii.gz)"));
    if (path.isEmpty())
        return;
    const auto fixed = m_project.data();
    const auto parameter = m_parameters->registration();
    auto result = std::make_shared<ProjectData>();
    auto display = std::make_shared<vtkSmartPointer<vtkImageData>>();
    m_tasks.submit(
        tr("平移配准"),
        [this, path, fixed, parameter, result, display](const Task &task) {
            const auto moving = m_import.import(path, {}, task);
            *result = m_processing.registerVolume(fixed, moving.volume, parameter, task);
            *display = m_processing.displayImage(result->volume, task);
        },
        [this, result, display] {
            m_displayImage = *display;
            m_displayLabels = nullptr;
            m_project.replace(*result);
            emit dataReady();
        });
}
void MainWindow::saveProject() {
    if (!hasData() || m_tasks.busy())
        return;
    const auto path = selectPath(this, "project", tr("保存项目"), tr("项目 (*.json)"), "project.json");
    if (path.isEmpty())
        return;
    const auto snapshot = m_project.data();
    m_tasks.submit(tr("保存项目"), [this, snapshot, path](const Task &task) {
        task.check();
        m_project.save(snapshot, path);
    });
}
void MainWindow::openProject() {
    if (m_tasks.busy())
        return;
    const auto path = selectPath(this, "project", tr("打开项目"), tr("项目 (*.json)"));
    if (path.isEmpty())
        return;
    auto result = std::make_shared<ProjectData>();
    auto display = std::make_shared<vtkSmartPointer<vtkImageData>>();
    auto labels = std::make_shared<vtkSmartPointer<vtkImageData>>();
    m_tasks.submit(
        tr("打开项目"),
        [this, path, result, display, labels](const Task &task) {
            task.check();
            *result = m_project.open(path);
            *display = m_processing.displayImage(result->volume, task);
            *labels = ImageBridge::labelsForDisplay(result->segmentation, *display, task);
        },
        [this, result, display, labels] {
            m_displayImage = *display;
            m_displayLabels = *labels;
            m_parameters->restore(result->processing);
            m_project.replace(*result);
        });
}
