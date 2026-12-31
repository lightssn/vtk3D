#pragma once
#include <QWidget>
#include <vtkSmartPointer.h>
#include "algorithms/MeasurementGeometry.h"
#include <QTimer>
class vtkImageData;
class vtkImageSlice;
class vtkImageResliceMapper;
class vtkPlane;
class vtkImageViewer2;
class vtkActor;
class vtkPolyData;
class QVTKOpenGLNativeWidget;
class QLabel;
class vtkImageMapToColors;
class vtkImageActor;
class vtkTextActor;
class vtkCellPicker;
class vtkBillboardTextActor3D;
class SliceView final : public QWidget {
    Q_OBJECT
  public:
    SliceView(const QString &title, int orientation, QWidget *parent = nullptr);
    ~SliceView() override;
    void setImage(vtkImageData *);
    void setDarkTheme(bool);
    void resetCamera();
    void setSliceBasis(const std::array<std::array<double, 3>, 3> &, bool oblique);
    int currentSlice() const;
    void setCursor(int x, int y, int z, bool visible = true,
                   const MeasurementGeometry::Point *world = nullptr);
    bool cursorVisible() const;
    void setLabels(vtkImageData *);
    void setOverlay(bool visible, int opacity);
    void setTool(int tool);
    void clearMeasurements();
    void undoMeasurement();
    int measurementCount() const { return int(m_measurements.size()); }
    void setPatientCoordinates(bool enabled);
    void setWandTolerance(double);
    QString measurementHint() const { return m_measurementHint; }
  signals:
    void cursorRequested(int x, int y, int z, bool activate = true);
    void rotationRequested(int axis, double radians);
    void obliqueCursorRequested(double x, double y, double z, bool activate);
    void measurementChanged(const QString &text);
    void measurementHintChanged(const QString &text);

  protected:
    bool eventFilter(QObject *, QEvent *) override;

  private:
    vtkSmartPointer<vtkImageViewer2> m_viewer;
    vtkSmartPointer<vtkImageResliceMapper> m_obliqueMapper, m_obliqueLabelMapper;
    vtkSmartPointer<vtkImageSlice> m_obliqueImage, m_obliqueLabels;
    vtkSmartPointer<vtkPlane> m_slicePlane, m_labelPlane;
    std::array<std::array<double, 3>, 3> m_basis{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    bool m_oblique = false;
    bool m_rotating = false;
    QPointF m_rotationVector;
    MeasurementGeometry::Point m_cursorWorld{};
    void updateObliquePlane();
    void updateCrosshair();
    QPointF screenPoint(const double *) const;
    bool beginRotation(const QPointF &);
    QVTKOpenGLNativeWidget *m_widget;
    QLabel *m_label;
    QLabel *m_sliceLabel;
    void setEmptyInput();
    bool m_hasData = false;
    bool m_draggingCursor = false;
    int m_orientation;
    int m_cursor[3] = {};
    vtkSmartPointer<vtkActor> m_crosshair;
    vtkSmartPointer<vtkPolyData> m_crosshairData;
    vtkSmartPointer<vtkImageActor> m_overlay;
    vtkSmartPointer<vtkImageMapToColors> m_labelColors;
    vtkSmartPointer<vtkCellPicker> m_picker;
    vtkSmartPointer<vtkActor> m_measurementActor;
    vtkSmartPointer<vtkPolyData> m_measurementData;
    vtkSmartPointer<vtkTextActor> m_directions[4];
    QString m_measurementHint;
    void setMeasurementHint(const QString &);
    struct Measurement {
        int slice;
        int tool;
        std::vector<MeasurementGeometry::Point> points;
        QString text;
        vtkSmartPointer<vtkBillboardTextActor3D> label;
        std::vector<std::vector<MeasurementGeometry::Point>> contours;
        double regionArea = 0;
        std::size_t selectedPixels = 0;
    };
    std::vector<Measurement> m_measurements;
    std::vector<MeasurementGeometry::Point> m_pending;
    int m_tool = 0;
    double m_wandTolerance = 50;
    bool m_overlayVisible = false, m_hasLabels = false, m_patientCoordinates = false;
    QTimer m_renderTimer, m_dragTimer;
    QPointF m_dragPosition;
    bool m_haveCursor = false;
    bool m_measurementPress = false;
    bool m_rightPressed = false, m_rightMoved = false;
    QPointF m_rightStart;
    double m_rightScale = 1;
    int m_dragMeasurement = -2; // -2：未拖动，-1：未完成的测量，其余为测量下标。
    int m_dragPoint = -1;
    MeasurementGeometry::Point m_dragOriginal{};
    void scheduleRender();
    bool pick(const QPointF &, MeasurementGeometry::Point &);
    void addMeasurementPoint(const QPointF &);
    void finishMeasurement();
    void selectRegion(const QPointF &);
    void commitMeasurement(Measurement);
    bool beginPointDrag(const QPointF &);
    void moveMeasurementPoint(const QPointF &);
    void endPointDrag(bool cancel = false);
    bool updateMeasurement(Measurement &);
    void updateMeasurements();
    void updateDirections();
    void requestCursor(const QPointF &position);
    void updateLabel();
};
