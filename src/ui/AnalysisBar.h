#pragma once
#include <QWidget>
#include <QJsonObject>
class QLabel;

class AnalysisBar final : public QWidget {
    Q_OBJECT
  public:
    explicit AnalysisBar(QWidget *parent = nullptr);
    void setCoordinates(const QString &);
    void setMeasurementHint(const QString &);
  signals:
    void toolChanged(int);
    void undoRequested();
    void clearRequested();
    void wandToleranceChanged(double);
  private:
    QLabel *m_coordinates, *m_hint;
};
