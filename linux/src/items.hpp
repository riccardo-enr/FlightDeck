// Items drawn in C++: time plots, the attitude indicator and trajectory lines.
#pragma once

#include <QQmlEngine>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QQuickPaintedItem>

#include "session.hpp"

class PlotItem : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  // Index into Session.signalNames, or -1 for the comparison overlay.
  Q_PROPERTY(int signalIndex MEMBER signal_ NOTIFY changed)
  // Stacked plots share the time axis of the lowest one.
  Q_PROPERTY(bool timeAxis MEMBER timeAxis_ NOTIFY changed)

 public:
  explicit PlotItem(QQuickItem* parent = nullptr);
  void paint(QPainter* painter) override;
  Q_INVOKABLE double timeAt(double x) const;

 signals:
  void changed();

 private:
  double plotWidth() const;
  int signal_ = 0;
  bool timeAxis_ = true;
};

// The whole run at a glance: its error, its events, and the part shown in the plots.
class TimelineItem : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT

 public:
  explicit TimelineItem(QQuickItem* parent = nullptr);
  void paint(QPainter* painter) override;
  Q_INVOKABLE double timeAt(double x) const;
};

class HorizonItem : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(double roll MEMBER roll_ NOTIFY changed)
  Q_PROPERTY(double pitch MEMBER pitch_ NOTIFY changed)

 public:
  explicit HorizonItem(QQuickItem* parent = nullptr);
  void paint(QPainter* painter) override;

 signals:
  void changed();

 private:
  double roll_ = 0, pitch_ = 0;
};

class TrackGeometry : public QQuick3DGeometry {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(int vehicle MEMBER vehicle_ NOTIFY changed)
  Q_PROPERTY(Layer layer MEMBER layer_ NOTIFY changed)
  Q_PROPERTY(float radius MEMBER radius_ NOTIFY changed)

 public:
  enum Layer { Actual, Reference, Prediction, Samples };
  Q_ENUM(Layer)
  TrackGeometry();

 signals:
  void changed();

 private:
  void rebuild();
  std::vector<fd::Line> lines() const;
  int vehicle_ = 0;
  Layer layer_ = Actual;
  float radius_ = 0.02f;
};

// One cube per occupied cell of the explored map, for the moment at the cursor.
class MapInstances : public QQuick3DInstancing {
  Q_OBJECT
  QML_ELEMENT

 public:
  MapInstances();

 protected:
  QByteArray getInstanceBuffer(int* count) override;

 private:
  void refresh();
  std::pair<const void*, double> shown_{nullptr, 0};  // the run, and the time of its map
};

// The predicted spread along the horizon of the selected vehicle, as ellipsoids.
class CovarianceInstances : public QQuick3DInstancing {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool steered MEMBER steered_)

 public:
  CovarianceInstances();

 protected:
  QByteArray getInstanceBuffer(int* count) override;

 private:
  bool steered_ = false;
};
