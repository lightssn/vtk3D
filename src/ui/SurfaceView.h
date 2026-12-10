#pragma once
#include <QWidget>
#include <vtkSmartPointer.h>
#include <QTimer>
class vtkActor;
class vtkRenderer;
class vtkGenericOpenGLRenderWindow;
class vtkPolyData;
class vtkAxesActor;
class vtkImageData;
class vtkImageSlice;
class vtkImageResliceMapper;
class vtkImplicitPlaneWidget2;
class vtkPlane;
class QCheckBox;
class vtkVolume;
class vtkGPUVolumeRayCastMapper;
class vtkPiecewiseFunction;
class vtkColorTransferFunction;
class QPushButton;
class QComboBox;
class QSlider;
class QSpinBox;
class QLabel;
class QVTKOpenGLNativeWidget;
class SurfaceView final : public QWidget {
    Q_OBJECT
  public:
    explicit SurfaceView(QWidget *parent = nullptr);
    ~SurfaceView() override;
    void setSurfaces(vtkPolyData *skin, vtkPolyData *bone);
    void setVolumeImage(vtkImageData *image, int presetGrayOffset);
    void setLayerVisible(int layer, bool visible);
    void setOpacity(int layer, int percent);
    void setDarkTheme(bool);
    void resetCamera();
    void setCursor(const double position[3], double size, bool visible);
    bool cursorVisible() const;

  private:
    vtkSmartPointer<vtkActor> m_actors[2];
    vtkSmartPointer<vtkActor> m_cursor;
    vtkSmartPointer<vtkPolyData> m_cursorData;
    vtkSmartPointer<vtkRenderer> m_cursorRenderer;
    vtkSmartPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkGenericOpenGLRenderWindow> m_window;
    QVTKOpenGLNativeWidget *m_widget;
    vtkSmartPointer<vtkRenderer> m_axesRenderer;
    vtkSmartPointer<vtkAxesActor> m_axes;
    unsigned long m_axesObserver = 0;
    QTimer m_renderTimer;
    vtkSmartPointer<vtkImageData> m_volumeImage;
    vtkSmartPointer<vtkVolume> m_volume;
    vtkSmartPointer<vtkGPUVolumeRayCastMapper> m_volumeMapper;
    vtkSmartPointer<vtkPiecewiseFunction> m_volumeOpacity;
    vtkSmartPointer<vtkColorTransferFunction> m_volumeColor;
    QPushButton *m_surfaceButton;
    QPushButton *m_volumeButton;
    QWidget *m_volumeControls;
    QComboBox *m_volumePreset;
    QSlider *m_opacitySlider;
    QLabel *m_opacityValue;
    QSpinBox *m_grayOffset;
    int m_defaultGrayOffset = 0;
    bool m_layerVisible[2] = {true, true};
    bool m_volumeMode = false;
    vtkSmartPointer<vtkImplicitPlaneWidget2> m_sectionWidget;
    vtkSmartPointer<vtkPlane> m_sectionPlane;
    vtkSmartPointer<vtkPlane> m_clipPlane;
    vtkSmartPointer<vtkImageResliceMapper> m_sectionMapper;
    vtkSmartPointer<vtkImageSlice> m_sectionSlice;
    QPushButton *m_sectionButton;
    QCheckBox *m_clipSection;
    QCheckBox *m_showSection;
    QCheckBox *m_flipSection;
    void resetSection();
    void updateSection();
    void updateSectionVisibility();
    void setVolumeMode(bool enabled);
    void updateVolumePreset();
    void scheduleRender();
    void updateAxes();
};
