#include "SurfaceView.h"
#include "CrosshairColors.h"
#include <vtkCellData.h>
#include <vtkUnsignedCharArray.h>
#include <QLabel>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkAxesActor.h>
#include <vtkCamera.h>
#include <vtkColorTransferFunction.h>
#include <vtkGPUVolumeRayCastMapper.h>
#include <vtkImageData.h>
#include <vtkImageProperty.h>
#include <vtkImageResliceMapper.h>
#include <vtkImageSlice.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkMath.h>
#include <vtkObjectFactory.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkImplicitPlaneRepresentation.h>
#include <vtkImplicitPlaneWidget2.h>
#include <vtkPlane.h>
#include <vtkPiecewiseFunction.h>
#include <vtkVolume.h>
#include <vtkVolumeProperty.h>
#include <vtkCallbackCommand.h>
#include <vtkCaptionActor2D.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <algorithm>
#include <cmath>

namespace {
class UprightCameraStyle final : public vtkInteractorStyleTrackballCamera {
  public:
    static UprightCameraStyle *New();
    vtkTypeMacro(UprightCameraStyle, vtkInteractorStyleTrackballCamera);

    void Rotate() override {
        auto *renderer = this->CurrentRenderer;
        if (!renderer) return;
        const int *size = renderer->GetSize();
        if (size[0] <= 0 || size[1] <= 0) return;
        const int *mouse = this->Interactor->GetEventPosition();
        const int *previous = this->Interactor->GetLastEventPosition();
        auto *camera = renderer->GetActiveCamera();
        const auto *focal = camera->GetFocalPoint();
        const auto *position = camera->GetPosition();
        const double x = position[0] - focal[0];
        const double y = position[1] - focal[1];
        const double z = position[2] - focal[2];
        const double horizontal = std::hypot(x, y);
        const double radius = std::hypot(horizontal, z);
        const double speed = vtkMath::RadiansFromDegrees(20.0 * this->MotionFactor);
        const double yaw = std::atan2(y, x) - speed * (mouse[0] - previous[0]) / size[0];
        const double limit = vtkMath::RadiansFromDegrees(89.0);
        // 限制俯仰，避免越过极点时画面翻转。
        const double pitch = std::clamp(std::atan2(z, horizontal) -
            speed * (mouse[1] - previous[1]) / size[1], -limit, limit);
        const double planarRadius = radius * std::cos(pitch);
        camera->SetPosition(focal[0] + planarRadius * std::cos(yaw),
                            focal[1] + planarRadius * std::sin(yaw),
                            focal[2] + radius * std::sin(pitch));
        camera->SetViewUp(0, 0, 1);
        if (this->AutoAdjustCameraClippingRange) renderer->ResetCameraClippingRange();
        if (this->Interactor->GetLightFollowCamera()) renderer->UpdateLightsGeometryToFollowCamera();
        this->Interactor->Render();
    }

    void Spin() override {}
};
vtkStandardNewMacro(UprightCameraStyle);

void setFrontCamera(vtkCamera *camera) {
    const auto *focal = camera->GetFocalPoint();
    camera->SetPosition(focal[0], focal[1] - camera->GetDistance(), focal[2]);
    camera->SetViewUp(0, 0, 1);
}
}

SurfaceView::SurfaceView(QWidget *parent) : QWidget(parent) {
    setObjectName("viewportCard");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    auto *header = new QWidget(this);
    header->setObjectName("viewportHeader");
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(12, 7, 12, 7);
    auto *title = new QLabel(tr("三维重建 · 3D Reconstruction"), header);
    title->setObjectName("viewportTitle");
    auto *hint = new QLabel(tr("左键旋转 · 滚轮缩放 · 中键平移"), header);
    hint->setObjectName("viewportMeta");
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint->setToolTip(hint->text());
    headerLayout->addWidget(title);
    m_surfaceButton = new QPushButton(tr("表面"), header);
    m_volumeButton = new QPushButton(tr("体渲染"), header);
    m_surfaceButton->setObjectName("surfaceMode");
    m_volumeButton->setObjectName("volumeMode");
    auto *modeButtons = new QButtonGroup(header);
    for (auto *button : {m_surfaceButton, m_volumeButton}) {
        button->setCheckable(true);
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        modeButtons->addButton(button);
        headerLayout->addWidget(button);
    }
    m_surfaceButton->setEnabled(false);
    m_surfaceButton->setToolTip(tr("应用处理与重建后可查看表面"));
    m_volumeButton->setEnabled(false);
    m_sectionButton = new QPushButton(tr("截面"), header);
    m_sectionButton->setObjectName("sectionMode");
    m_sectionButton->setCheckable(true);
    m_sectionButton->setEnabled(false);
    headerLayout->addWidget(m_sectionButton);
    headerLayout->addWidget(hint, 1, Qt::AlignRight);
    layout->addWidget(header);
    m_volumeControls = new QWidget(this);
    auto *controls = new QHBoxLayout(m_volumeControls);
    controls->setContentsMargins(10, 2, 10, 4);
    m_volumePreset = new QComboBox(m_volumeControls);
    m_volumePreset->addItems({tr("骨骼"), tr("软组织")});
    m_opacitySlider = new QSlider(Qt::Horizontal, m_volumeControls);
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setValue(100);
    m_opacityValue = new QLabel(m_volumeControls);
    m_grayOffset = new QSpinBox(m_volumeControls);
    m_grayOffset->setRange(-4096, 4096);
    m_grayOffset->setToolTip(tr("平移预设使用的灰度范围，适配灰度编码不同的影像"));
    auto *resetPreset = new QPushButton(tr("恢复预设"), m_volumeControls);
    controls->addWidget(new QLabel(tr("预设"), m_volumeControls));
    controls->addWidget(m_volumePreset);
    controls->addWidget(new QLabel(tr("不透明度"), m_volumeControls));
    controls->addWidget(m_opacitySlider, 1);
    controls->addWidget(m_opacityValue);
    controls->addWidget(new QLabel(tr("灰度偏移"), m_volumeControls));
    controls->addWidget(m_grayOffset);
    controls->addWidget(resetPreset);
    layout->addWidget(m_volumeControls);
    m_volumeControls->hide();
    auto *sectionControls = new QWidget(this);
    auto *sectionLayout = new QHBoxLayout(sectionControls);
    sectionLayout->setContentsMargins(10, 2, 10, 4);
    m_clipSection = new QCheckBox(tr("裁剪一侧"), sectionControls);
    m_showSection = new QCheckBox(tr("截面影像"), sectionControls);
    m_flipSection = new QCheckBox(tr("反转裁剪侧"), sectionControls);
    m_clipSection->setChecked(true);
    m_showSection->setChecked(true);
    auto *resetSectionButton = new QPushButton(tr("重置平面"), sectionControls);
    sectionLayout->addWidget(m_clipSection);
    sectionLayout->addWidget(m_showSection);
    sectionLayout->addWidget(m_flipSection);
    sectionLayout->addStretch();
    sectionLayout->addWidget(resetSectionButton);
    layout->addWidget(sectionControls);
    sectionControls->hide();
    m_sectionButton->setToolTip(tr("左键拖箭头旋转截面，中键拖动平移，方向键沿法向移动"));
    auto *widget = new QVTKOpenGLNativeWidget(this);
    m_widget = widget;
    layout->addWidget(widget, 1);
    widget->setMinimumSize(240, 200);
    m_window = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    widget->setRenderWindow(m_window);
    m_renderer = vtkSmartPointer<vtkRenderer>::New();
    m_window->AddRenderer(m_renderer);
    vtkNew<UprightCameraStyle> cameraStyle;
    cameraStyle->SetDefaultRenderer(m_renderer);
    widget->interactor()->SetInteractorStyle(cameraStyle);
    setFrontCamera(m_renderer->GetActiveCamera());
    m_volumeMapper = vtkSmartPointer<vtkGPUVolumeRayCastMapper>::New();
    m_volumeColor = vtkSmartPointer<vtkColorTransferFunction>::New();
    m_volumeOpacity = vtkSmartPointer<vtkPiecewiseFunction>::New();
    vtkNew<vtkVolumeProperty> volumeProperty;
    volumeProperty->SetColor(m_volumeColor);
    volumeProperty->SetScalarOpacity(m_volumeOpacity);
    volumeProperty->SetInterpolationTypeToLinear();
    volumeProperty->ShadeOn();
    m_volume = vtkSmartPointer<vtkVolume>::New();
    m_volume->SetMapper(m_volumeMapper);
    m_volume->SetProperty(volumeProperty);
    m_volume->VisibilityOff();
    m_volume->PickableOff();
    m_renderer->AddVolume(m_volume);
    m_sectionPlane = vtkSmartPointer<vtkPlane>::New();
    m_clipPlane = vtkSmartPointer<vtkPlane>::New();
    m_sectionMapper = vtkSmartPointer<vtkImageResliceMapper>::New();
    m_sectionMapper->SliceFacesCameraOff();
    m_sectionMapper->SliceAtFocalPointOff();
    m_sectionMapper->JumpToNearestSliceOff();
    m_sectionMapper->SetSlicePlane(m_sectionPlane);
    m_sectionSlice = vtkSmartPointer<vtkImageSlice>::New();
    m_sectionSlice->SetMapper(m_sectionMapper);
    m_sectionSlice->GetProperty()->SetColorWindow(2000);
    m_sectionSlice->GetProperty()->SetColorLevel(1000);
    m_sectionSlice->GetProperty()->SetInterpolationTypeToLinear();
    m_sectionSlice->VisibilityOff();
    m_sectionSlice->PickableOff();
    m_sectionSlice->UseBoundsOff();
    m_renderer->AddViewProp(m_sectionSlice);
    vtkNew<vtkImplicitPlaneRepresentation> planeRepresentation;
    planeRepresentation->SetPlaceFactor(1.0);
    planeRepresentation->DrawPlaneOff();
    planeRepresentation->OutsideBoundsOff();
    m_sectionWidget = vtkSmartPointer<vtkImplicitPlaneWidget2>::New();
    m_sectionWidget->SetRepresentation(planeRepresentation);
    m_sectionWidget->SetInteractor(widget->interactor());
    m_sectionWidget->SetDefaultRenderer(m_renderer);
    vtkNew<vtkCallbackCommand> moveSection;
    moveSection->SetClientData(this);
    moveSection->SetCallback([](vtkObject *, unsigned long, void *context, void *) {
        static_cast<SurfaceView *>(context)->updateSection();
    });
    m_sectionWidget->AddObserver(vtkCommand::InteractionEvent, moveSection);
    for (int i = 0; i < 2; ++i) {
        m_actors[i] = vtkSmartPointer<vtkActor>::New();
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->ScalarVisibilityOff();
        m_actors[i]->SetMapper(mapper);
        m_actors[i]->VisibilityOff();
        m_actors[i]->GetProperty()->SetColor(i ? 0.92 : 0.94, i ? 0.9 : 0.68, i ? 0.78 : 0.56);
        m_actors[i]->GetProperty()->SetOpacity(i ? 1 : 0.34);
        m_renderer->AddActor(m_actors[i]);
    }
    // A transparent overlay keeps the locator visible even inside an opaque bone surface.
    m_window->SetNumberOfLayers(3);
    m_cursorRenderer = vtkSmartPointer<vtkRenderer>::New();
    m_cursorRenderer->SetLayer(1);
    m_cursorRenderer->InteractiveOff();
    m_cursorRenderer->SetActiveCamera(m_renderer->GetActiveCamera());
    m_window->AddRenderer(m_cursorRenderer);
    m_cursorData = vtkSmartPointer<vtkPolyData>::New();
    vtkNew<vtkPolyDataMapper> cursorMapper;
    cursorMapper->SetInputData(m_cursorData);
    cursorMapper->SetScalarModeToUseCellData();
    cursorMapper->SetColorModeToDirectScalars();
    cursorMapper->ScalarVisibilityOn();
    m_cursor = vtkSmartPointer<vtkActor>::New();
    m_cursor->SetMapper(cursorMapper);
    m_cursor->GetProperty()->SetLighting(false);
    m_cursor->GetProperty()->SetLineWidth(2);
    m_cursor->PickableOff();
    m_cursor->UseBoundsOff();
    m_cursor->VisibilityOff();
    m_cursorRenderer->AddActor(m_cursor);
    vtkNew<vtkPoints> points;
    points->SetNumberOfPoints(6);
    vtkNew<vtkCellArray> lines;
    vtkNew<vtkUnsignedCharArray> colors;
    colors->SetNumberOfComponents(3);
    for (int axis = 0; axis < 3; ++axis) {
        const vtkIdType ids[] = {2 * axis, 2 * axis + 1};
        lines->InsertNextCell(2, ids);
        colors->InsertNextTypedTuple(CrosshairColors[axis].data());
    }
    m_cursorData->SetPoints(points);
    m_cursorData->SetLines(lines);
    m_cursorData->GetCellData()->SetScalars(colors);
    // 独立透明图层和相机：只同步观察方向，不复制主相机的距离或缩放。
    m_axesRenderer = vtkSmartPointer<vtkRenderer>::New();
    m_axesRenderer->SetLayer(2);
    m_axesRenderer->InteractiveOff();
    m_window->AddRenderer(m_axesRenderer);
    m_axes = vtkSmartPointer<vtkAxesActor>::New();
    m_axes->SetShaftTypeToCylinder();
    m_axes->SetCylinderRadius(0.025);
    m_axes->SetConeRadius(0.09);
    m_axes->SetCylinderResolution(16);
    m_axes->SetConeResolution(20);
    m_axes->SetTotalLength(1, 1, 1);
    m_axes->SetNormalizedShaftLength(0.75, 0.75, 0.75);
    m_axes->SetNormalizedTipLength(0.25, 0.25, 0.25);
    m_axes->PickableOff();
    const double axisColors[][3] = {{1, 0.25, 0.25}, {0.2, 0.85, 0.35}, {0.25, 0.6, 1}};
    vtkProperty *shafts[] = {m_axes->GetXAxisShaftProperty(), m_axes->GetYAxisShaftProperty(), m_axes->GetZAxisShaftProperty()};
    vtkProperty *tips[] = {m_axes->GetXAxisTipProperty(), m_axes->GetYAxisTipProperty(), m_axes->GetZAxisTipProperty()};
    vtkCaptionActor2D *captions[] = {m_axes->GetXAxisCaptionActor2D(), m_axes->GetYAxisCaptionActor2D(), m_axes->GetZAxisCaptionActor2D()};
    for (int axis = 0; axis < 3; ++axis) {
        for (auto *property : {shafts[axis], tips[axis]}) {
            property->SetColor(axisColors[axis][0], axisColors[axis][1], axisColors[axis][2]);
            property->SetAmbient(1);
            property->SetDiffuse(0);
        }
        captions[axis]->GetCaptionTextProperty()->SetColor(axisColors[axis][0], axisColors[axis][1], axisColors[axis][2]);
        captions[axis]->GetCaptionTextProperty()->BoldOn();
        captions[axis]->GetCaptionTextProperty()->ShadowOff();
        captions[axis]->GetTextActor()->SetTextScaleModeToNone();
    }
    m_axesRenderer->AddActor(m_axes);
    auto *axesCamera = m_axesRenderer->GetActiveCamera();
    axesCamera->ParallelProjectionOn();
    axesCamera->SetParallelScale(1.45);
    axesCamera->SetClippingRange(0.1, 10);
    vtkNew<vtkCallbackCommand> syncAxes;
    syncAxes->SetClientData(this);
    syncAxes->SetCallback([](vtkObject *, unsigned long, void *context, void *) {
        static_cast<SurfaceView *>(context)->updateAxes();
    });
    m_axesObserver = m_renderer->AddObserver(vtkCommand::StartEvent, syncAxes);
    m_renderTimer.setSingleShot(true);
    m_renderTimer.setInterval(16);
    connect(&m_renderTimer, &QTimer::timeout, this, [this] { m_window->Render(); });
    connect(m_surfaceButton, &QPushButton::clicked, this, [this] { setVolumeMode(false); });
    connect(m_volumeButton, &QPushButton::clicked, this, [this] { setVolumeMode(true); });
    connect(m_sectionButton, &QPushButton::toggled, sectionControls, &QWidget::setVisible);
    connect(m_sectionButton, &QPushButton::toggled, this, &SurfaceView::updateSectionVisibility);
    connect(m_clipSection, &QCheckBox::toggled, this, &SurfaceView::updateSectionVisibility);
    connect(m_showSection, &QCheckBox::toggled, this, &SurfaceView::updateSectionVisibility);
    connect(m_flipSection, &QCheckBox::toggled, this, &SurfaceView::updateSection);
    connect(resetSectionButton, &QPushButton::clicked, this, &SurfaceView::resetSection);
    connect(m_volumePreset, &QComboBox::currentIndexChanged, this, [this] {
        m_opacitySlider->setValue(100);
        updateVolumePreset();
    });
    connect(m_opacitySlider, &QSlider::valueChanged, this, &SurfaceView::updateVolumePreset);
    connect(m_grayOffset, &QSpinBox::valueChanged, this, &SurfaceView::updateVolumePreset);
    connect(resetPreset, &QPushButton::clicked, this, [this] {
        const QSignalBlocker blocker(m_grayOffset);
        m_grayOffset->setValue(m_defaultGrayOffset);
        m_opacitySlider->setValue(100);
        updateVolumePreset();
    });
    updateVolumePreset();
    setDarkTheme(true);
}
SurfaceView::~SurfaceView() {
    m_sectionWidget->Off();
    m_renderer->RemoveObserver(m_axesObserver);
}
void SurfaceView::updateAxes() {
    const int *size = m_window->GetSize();
    if (size[0] <= 0 || size[1] <= 0) return;
    const double ratio = m_widget->devicePixelRatioF();
    const double margin = 8 * ratio;
    const double side = std::max(1.0, std::min({104 * ratio, size[0] - 2 * margin, size[1] - 2 * margin}));
    m_axesRenderer->SetViewport(margin / size[0], margin / size[1],
        (margin + side) / size[0], (margin + side) / size[1]);
    auto *mainCamera = m_renderer->GetActiveCamera();
    double direction[3];
    mainCamera->GetDirectionOfProjection(direction);
    auto *camera = m_axesRenderer->GetActiveCamera();
    camera->SetFocalPoint(0, 0, 0);
    camera->SetPosition(-4 * direction[0], -4 * direction[1], -4 * direction[2]);
    camera->SetViewUp(mainCamera->GetViewUp());
    const int fontSize = int(std::lround(13 * ratio));
    for (auto *caption : {m_axes->GetXAxisCaptionActor2D(), m_axes->GetYAxisCaptionActor2D(), m_axes->GetZAxisCaptionActor2D()})
        caption->GetCaptionTextProperty()->SetFontSize(fontSize);
}
void SurfaceView::setSurfaces(vtkPolyData *skin, vtkPolyData *bone) {
    m_cursor->VisibilityOff();
    vtkPolyData *layers[] = {skin, bone};
    bool hasSurface = false;
    for (int i = 0; i < 2; ++i) {
        if (!layers[i]) m_actors[i]->ReleaseGraphicsResources(m_window);
        vtkPolyDataMapper::SafeDownCast(m_actors[i]->GetMapper())->SetInputData(layers[i]);
        hasSurface |= layers[i] && layers[i]->GetNumberOfCells() > 0;
    }
    m_surfaceButton->setEnabled(hasSurface);
    const bool useVolume = !hasSurface && m_volumeButton->isEnabled();
    setVolumeMode(useVolume);
    scheduleRender();
}
void SurfaceView::setVolumeImage(vtkImageData *image, int presetGrayOffset) {
    if (m_volumeImage.GetPointer() == image) return;
    m_volumeImage = image;
    m_defaultGrayOffset = presetGrayOffset;
    m_grayOffset->setValue(presetGrayOffset);
    if (!image) {
        // GPU 映射器缓存体纹理与变换后的输入。丢弃旧映射器以释放两者。
        m_volumeMapper->ReleaseGraphicsResources(m_window);
        m_volumeMapper = vtkSmartPointer<vtkGPUVolumeRayCastMapper>::New();
        m_volume->SetMapper(m_volumeMapper);
    } else {
        m_volumeMapper->SetInputData(image);
    }
    m_sectionMapper->SetInputData(image);
    const bool hasVolume = image && image->GetDataDimension() == 3;
    m_volumeButton->setEnabled(hasVolume);
    m_sectionButton->setEnabled(hasVolume);
    if (!hasVolume) m_sectionButton->setChecked(false);
    else resetSection();
    if (!hasVolume) setVolumeMode(false);
    if (image) {
        setFrontCamera(m_renderer->GetActiveCamera());
        // 用影像范围初始化相机，导入后立即切换也能看到完整体数据。
        m_renderer->ResetCamera(image->GetBounds());
        m_renderer->ResetCameraClippingRange(image->GetBounds());
    }
    scheduleRender();
}

void SurfaceView::resetSection() {
    if (!m_volumeImage || m_volumeImage->GetDataDimension() != 3) return;
    auto *representation = static_cast<vtkImplicitPlaneRepresentation *>(m_sectionWidget->GetRepresentation());
    double bounds[6];
    m_volumeImage->GetBounds(bounds);
    representation->PlaceWidget(bounds);
    representation->SetOrigin(m_volumeImage->GetCenter());
    representation->SetNormal(0, 0, 1);
    updateSection();
}

void SurfaceView::updateSection() {
    auto *representation = static_cast<vtkImplicitPlaneRepresentation *>(m_sectionWidget->GetRepresentation());
    representation->GetPlane(m_sectionPlane);
    const auto *normal = m_sectionPlane->GetNormal();
    const double sign = m_flipSection->isChecked() ? -1.0 : 1.0;
    const auto *origin = m_sectionPlane->GetOrigin();
    double gap = 0.0;
    if (m_volumeImage && m_showSection->isChecked()) {
        // 留出很小的间隙，避免裁剪边界与截面同时绘制在同一位置。
        const auto *spacing = m_volumeImage->GetSpacing();
        gap = sign * 0.1 * std::min({spacing[0], spacing[1], spacing[2]});
    }
    m_clipPlane->SetOrigin(origin[0] + gap * normal[0], origin[1] + gap * normal[1],
                           origin[2] + gap * normal[2]);
    m_clipPlane->SetNormal(sign * normal[0], sign * normal[1], sign * normal[2]);
    scheduleRender();
}

void SurfaceView::updateSectionVisibility() {
    const bool enabled = m_sectionButton->isChecked();
    const bool clip = enabled && m_clipSection->isChecked();
    m_flipSection->setEnabled(clip);
    m_sectionSlice->SetVisibility(enabled && m_showSection->isChecked());
    updateSection();
    for (auto *mapper : {static_cast<vtkAbstractMapper *>(m_actors[0]->GetMapper()), static_cast<vtkAbstractMapper *>(m_actors[1]->GetMapper()), static_cast<vtkAbstractMapper *>(m_volumeMapper.GetPointer())}) {
        if (clip && mapper->GetNumberOfClippingPlanes() == 0)
            mapper->AddClippingPlane(m_clipPlane);
        else if (!clip && mapper->GetNumberOfClippingPlanes() != 0)
            mapper->RemoveClippingPlane(m_clipPlane);
    }
    m_sectionWidget->SetEnabled(enabled);
    scheduleRender();
}

void SurfaceView::setVolumeMode(bool enabled) {
    if (enabled && !m_volumeMode) {
        m_widget->makeCurrent();
        const bool supported = m_widget->isValid() &&
            m_volumeMapper->IsRenderSupported(m_window, m_volume->GetProperty());
        m_widget->doneCurrent();
        if (!supported) {
            m_volumeButton->setChecked(false);
            m_surfaceButton->setChecked(m_surfaceButton->isEnabled());
            QMessageBox::warning(this, tr("体渲染"), tr("当前图形环境不支持 GPU 体渲染。"));
            return;
        }
    }
    m_volumeMode = enabled;
    m_surfaceButton->setChecked(!enabled && m_surfaceButton->isEnabled());
    m_volumeButton->setChecked(enabled);
    m_volumeControls->setVisible(enabled);
    m_volume->SetVisibility(enabled);
    for (int i = 0; i < 2; ++i)
        setLayerVisible(i, m_layerVisible[i]);
    m_renderer->ResetCameraClippingRange();
    scheduleRender();
}

void SurfaceView::updateVolumePreset() {
    const int percent = m_opacitySlider->value();
    const double opacity = percent / 100.0;
    m_opacityValue->setText(QStringLiteral("%1%").arg(percent));
    m_volumeColor->RemoveAllPoints();
    m_volumeOpacity->RemoveAllPoints();
    const int offset = m_grayOffset->value();
    auto color = [&](double gray, double r, double g, double b) {
        m_volumeColor->AddRGBPoint(gray + offset, r, g, b);
    };
    auto alpha = [&](double gray, double value) {
        m_volumeOpacity->AddPoint(gray + offset, value * opacity);
    };
    if (m_volumePreset->currentIndex() == 0) {
        color(150, 0.55, 0.34, 0.23);
        color(650, 0.93, 0.80, 0.62);
        color(1400, 1.0, 0.96, 0.86);
        alpha(80, 0);
        alpha(250, 0.12);
        alpha(1400, 0.85);
    } else {
        color(-150, 0.45, 0.20, 0.13);
        color(80, 0.88, 0.53, 0.39);
        color(300, 0.99, 0.86, 0.71);
        alpha(-180, 0);
        alpha(-30, 0.04);
        alpha(100, 0.13);
        alpha(300, 0.03);
        alpha(450, 0);
    }
    scheduleRender();
}
void SurfaceView::setLayerVisible(int layer, bool visible) {
    m_layerVisible[layer] = visible;
    auto *mapper = vtkPolyDataMapper::SafeDownCast(m_actors[layer]->GetMapper());
    m_actors[layer]->SetVisibility(!m_volumeMode && visible && mapper->GetInput());
    scheduleRender();
}
void SurfaceView::setOpacity(int layer, int percent) {
    m_actors[layer]->GetProperty()->SetOpacity(percent / 100.0);
    scheduleRender();
}
void SurfaceView::setDarkTheme(bool dark) {
    m_renderer->SetBackground(dark ? 0.05 : 0.85, dark ? 0.07 : 0.87, dark ? 0.09 : 0.9);
    scheduleRender();
}
void SurfaceView::resetCamera() {
    setFrontCamera(m_renderer->GetActiveCamera());
    m_renderer->ResetCamera();
    m_renderer->ResetCameraClippingRange();
    scheduleRender();
}

bool SurfaceView::cursorVisible() const {
    return m_cursor->GetVisibility() != 0;
}
void SurfaceView::setCursor(const double position[3], double size, bool visible) {
    auto *points = m_cursorData->GetPoints();
    for (int axis = 0; axis < 3; ++axis) {
        for (int end = 0; end < 2; ++end) {
            double point[] = {position[0], position[1], position[2]};
            point[axis] += (end ? 1 : -1) * size;
            points->SetPoint(2 * axis + end, point);
        }
    }
    points->Modified();
    m_cursor->SetVisibility(visible);
    scheduleRender();
}
void SurfaceView::scheduleRender() {
    if (!m_renderTimer.isActive()) m_renderTimer.start();
}
