#pragma once
#include <QWidget>
#include <array>
#include <vtkSmartPointer.h>
#include "data/ProjectData.h"
class SliceView;
class SurfaceView;
class vtkImageData;
class vtkPolyData;
class QLabel;
class FourViewer final : public QWidget {
    Q_OBJECT
  public:
    explicit FourViewer(QWidget *parent = nullptr);
    ~FourViewer() override;
    void clearData();
    void setData(vtkImageData *, vtkPolyData *skin, vtkPolyData *bone,
                 const VolumeData &, vtkImageData *labels = nullptr);
  public slots:
    void setDarkTheme(bool);
    void resetCameras();
    void setSkinVisible(bool);
    void setBoneVisible(bool);
    void setSkinOpacity(int);
    void setBoneOpacity(int);
    void setTool(int);
    void undoMeasurement();
    void clearMeasurements();
    void setOverlay(bool visible, int opacity);
    void setWandTolerance(double);
  signals:
    void coordinatesChanged(const QString &);
    void measurementHintChanged(const QString &);

  private:
    SliceView *m_slices[3];
    SurfaceView *m_surface;
    bool m_updatingCursor = false;
    bool m_cursorVisible = false;
    vtkSmartPointer<vtkImageData> m_image;
    VolumeData m_source;
    int m_cursor[3] = {};
    bool m_haveCursor = false;
    bool m_oblique = false;
    std::array<double, 3> m_cursorWorld{};
    int m_activeSlice = 0;
    using Basis = std::array<std::array<double, 3>, 3>;
    Basis m_basis{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    void rotatePlanes(int axis, double radians);
    void resetPlanes();
    void updateCursor(int x, int y, int z, bool activate);
    void updateCursorPosition(const std::array<double, 3> &world, bool activate);
};
