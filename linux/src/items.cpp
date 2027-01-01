#include "items.hpp"

#include <QPainter>
#include <QPainterPath>

namespace {
// Keep in step with Theme.qml.
const QColor kMain("#f5d142"), kSecond("#56b4e9"), kDim("#a3a3a3"), kLine("#474747"), kGrid("#2b2b2b"),
    kPlot("#161616"), kWarm("#ff7f50"), kViolet("#9a8fd0");
constexpr double kAxisWidth = 46;

Session* session() { return Session::create(nullptr, nullptr); }

QFont mono(int size) {
  QFont f("monospace");
  f.setStyleHint(QFont::Monospace);
  f.setPixelSize(size);
  return f;
}

// The smallest of 1, 2 or 5 times a power of ten that is at least `least`.
double roundStep(double least) {
  const double power = std::pow(10, std::floor(std::log10(least)));
  for (double m : {1.0, 2.0, 5.0})
    if (m * power >= least * (1 - 1e-9)) return m * power;
  return 10 * power;
}

// Steps people read times in. Labels need about 60 pixels each.
double timeStep(double span, double width) {
  for (double s : {1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800})
    if (s / span * width >= 60) return s;
  return 3600;
}

// Draws at most a minimum and a maximum per pixel column, so short spikes always show.
void drawCurve(QPainter* p, const fd::Curve& c, double from, double span, const QRectF& r,
               double low, double high, const QPen& pen) {
  const auto x = [&](double t) { return r.left() + (t - from) / span * r.width(); };
  const auto y = [&](double v) { return r.bottom() - (v - low) / (high - low) * r.height(); };
  QPolygonF line;
  // Qt draws lines one device pixel wide many times faster than thicker ones, so a thick line is
  // several thin ones side by side.
  const double scale = p->device()->devicePixelRatioF(), extra = std::max(0.0, pen.widthF() - 1 / scale);
  const int passes = extra * scale < 0.1 ? 1 : std::max(2, int(std::lround(pen.widthF() * scale)));
  QPen thin = pen;
  thin.setWidthF(1);
  thin.setCosmetic(true);
  p->setPen(thin);
  const auto flush = [&] {
    if (line.size() > 1)
      for (int i = 0; i < passes; ++i) {
        const double shift = passes == 1 ? 0 : extra * (double(i) / (passes - 1) - 0.5);
        p->drawPolyline(line.translated(shift * 0.6, shift));
      }
    line.clear();
  };
  double last = -1e18;
  for (size_t i = 0; i < c.t.size();) {
    if (std::isnan(c.v[i]) || c.t[i] - last > 1) flush();
    if (std::isnan(c.v[i])) { ++i; continue; }
    size_t lo = i, hi = i, j = i;
    const double edge = c.t[i] + span / r.width();
    for (; j < c.t.size() && c.t[j] < edge && !std::isnan(c.v[j]); ++j) {
      if (c.v[j] < c.v[lo]) lo = j;
      if (c.v[j] > c.v[hi]) hi = j;
      last = c.t[j];
    }
    if (hi < lo) std::swap(lo, hi);
    line << QPointF(x(c.t[lo]), y(c.v[lo]));
    if (lo != hi) line << QPointF(x(c.t[hi]), y(c.v[hi]));
    i = std::max(j, i + 1);
  }
  flush();
}
}  // namespace

PlotItem::PlotItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  const auto redraw = [this] { update(); };
  connect(this, &PlotItem::changed, this, redraw);
  connect(session(), &Session::frameChanged, this, redraw);
  connect(session(), &Session::viewChanged, this, redraw);
  connect(session(), &Session::comparisonChanged, this, redraw);
  connect(session(), &Session::hoverChanged, this, redraw);
}

double PlotItem::plotWidth() const { return std::max(1.0, width() - kAxisWidth - 8); }

double PlotItem::timeAt(double x) const {
  return session()->viewStart() +
         std::clamp((x - kAxisWidth) / plotWidth(), 0.0, 1.0) * session()->window();
}

void PlotItem::paint(QPainter* p) {
  const QRectF r(kAxisWidth, 1, plotWidth(), std::max(1.0, height() - (timeAxis_ ? 20 : 4)));
  const Session& s = *session();
  fd::Curve main, other;
  double from = 0, span = s.window();
  if (signal_ < 0) {
    const fd::Comparison& c = s.comparisonResult();
    main = c.errorA, other = c.errorB;
    span = std::max(0.1, c.duration);
  } else {
    from = s.viewStart();
    if (const fd::Vehicle* v = s.current()) {
      main = v->curve(fd::Signal(signal_), from, from + span);
      other = v->setpointCurve(fd::Signal(signal_), from, from + span);
    }
  }
  const bool isForce = signal_ >= int(fd::Signal::ForceX) && signal_ <= int(fd::Signal::ForceZ);
  double low = std::numeric_limits<double>::infinity(), high = -low;
  for (const auto* c : {&main, &other})
    for (double v : c->v)
      if (!std::isnan(v)) low = std::min(low, v), high = std::max(high, v);
  const bool empty = low > high;
  if (empty) low = 0, high = 1;
  const bool positive = low >= 0;
  if (signal_ <= 0) low = 0;  // errors read best from zero
  const double pad = std::max((high - low) * 0.08, 0.05);
  high += pad;
  if (signal_ > 0) low = positive ? std::max(0.0, low - pad) : low - pad;

  p->setRenderHint(QPainter::Antialiasing, false);  // straight lines stay sharp
  p->fillRect(r, kPlot);
  if (s.hasSegment() && signal_ >= 0) {
    const auto x = [&](double t) { return r.left() + std::clamp((t - from) / span, 0.0, 1.0) * r.width(); };
    p->fillRect(QRectF(QPointF(x(s.segmentStart()), r.top()), QPointF(x(s.segmentEnd()), r.bottom())), QColor(255, 255, 255, 26));
  }
  p->setFont(mono(10));
  const double rise = roundStep((high - low) / std::clamp(r.height() / 24, 1.0, 10.0));
  const int digits = std::max(0, int(-std::floor(std::log10(rise) + 1e-9)));
  for (double i = std::ceil(low / rise); i * rise <= high; ++i) {
    const double y = r.bottom() - (i * rise - low) / (high - low) * r.height();
    p->setPen(kGrid);
    p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    if (empty) continue;
    p->setPen(kLine);
    p->drawLine(QPointF(r.left() - 4, y), QPointF(r.left(), y));
    p->setPen(kDim);
    p->drawText(QRectF(0, std::clamp(y - 6, 0.0, height() - 12), kAxisWidth - 7, 12), Qt::AlignRight | Qt::AlignVCenter,
                QString::number(i * rise + 0.0, 'f', digits));
  }
  // Time labels count from the start of the run, or of the segment when comparing.
  const double base = signal_ < 0 ? 0 : from - s.start(), step = timeStep(span, r.width());
  for (double t = std::ceil(base / step) * step; t <= base + span + 1e-6; t += step) {
    const double x = r.left() + (t - base) / span * r.width();
    p->setPen(kGrid);
    p->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    if (!timeAxis_) continue;
    p->setPen(kLine);
    p->drawLine(QPointF(x, r.bottom()), QPointF(x, r.bottom() + 4));
    p->setPen(kDim);
    p->drawText(QRectF(std::min(x - 30, width() - 60), r.bottom() + 5, 60, 12), Qt::AlignCenter, QString::number(t, 'f', 0) + " s");
  }
  p->setPen(kLine);
  p->setBrush(Qt::NoBrush);
  p->drawRect(r);
  p->setRenderHint(QPainter::Antialiasing, true);
  if (empty) {
    p->setPen(kDim);
    p->setFont(mono(11));
    p->drawText(r, Qt::AlignCenter, "No data");
  }
  p->save();
  p->setClipRect(r.adjusted(0, -2, 0, 2));
  drawCurve(p, other, from, span, r, low, high,
            signal_ < 0 || isForce ? QPen(kSecond, 1.4) : QPen(QColor(255, 255, 255, 130), 1, Qt::DashLine));
  drawCurve(p, main, from, span, r, low, high, QPen(kMain, 1.4));
  p->restore();
  if (signal_ >= 0 && s.current()) {
    const double x = r.left() + (s.cursor() - from) / span * r.width();
    p->setPen(QPen(Qt::white, 1));
    p->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    if (const double h = r.left() + (s.hover() - from) / span * r.width(); h >= r.left() && h <= r.right()) {
      p->setPen(QPen(kDim, 1, Qt::DotLine));
      p->drawLine(QPointF(h, r.top()), QPointF(h, r.bottom()));
    }
  }
}

TimelineItem::TimelineItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  const auto redraw = [this] { update(); };
  connect(session(), &Session::frameChanged, this, redraw);
  connect(session(), &Session::overviewChanged, this, redraw);
}

double TimelineItem::timeAt(double x) const {
  return session()->start() + std::clamp(x / std::max(1.0, width()), 0.0, 1.0) * (session()->end() - session()->start());
}

void TimelineItem::paint(QPainter* p) {
  const Session& s = *session();
  const double from = s.start(), span = std::max(0.001, s.end() - from);
  const auto x = [&](double t) { return std::clamp((t - from) / span, 0.0, 1.0) * width(); };
  const QRectF r(0, 11, width(), std::max(1.0, height() - 26));
  p->setPen(Qt::NoPen);
  const auto band = [&](double a, double b, QColor color, int alpha) {
    color.setAlpha(alpha);
    p->fillRect(QRectF(QPointF(x(a), r.top()), QPointF(std::max(x(b), x(a) + 1), r.bottom())), color);
  };
  p->fillRect(r, kPlot);
  band(s.viewStart(), s.viewStart() + s.window(), Qt::white, 24);
  if (s.hasSegment()) band(s.segmentStart(), s.segmentEnd(), Qt::white, 50);
  p->setFont(mono(10));
  const double step = timeStep(span, width());
  for (double t = 0; t <= span; t += step) {
    const double at = x(from + t);
    p->setPen(kLine);
    p->drawLine(QPointF(at, r.top()), QPointF(at, r.bottom() + 3));
    p->setPen(kDim);
    p->drawText(QRectF(std::clamp(at - 30, 0.0, width() - 60), r.bottom() + 3, 60, 12),
                t == 0 ? Qt::AlignLeft : at > width() - 30 ? Qt::AlignRight : Qt::AlignHCenter, QString::number(t, 'f', 0) + " s");
  }
  double low = std::numeric_limits<double>::infinity(), high = -low;
  for (double v : s.overview().v)
    if (!std::isnan(v)) low = std::min(low, v), high = std::max(high, v);
  if (low <= high) drawCurve(p, s.overview(), from, span, r.adjusted(0, 3, 0, -3), std::min(0.0, low), std::max(high, low + 0.1), QPen(kDim, 1.2));
  for (const fd::Event& e : s.eventList()) {
    const QColor color = e.kind == fd::Event::ErrorPeak ? kWarm : e.kind == fd::Event::SlowSolve ? kViolet : kDim;
    p->setPen(Qt::NoPen);
    p->setBrush(color);
    p->drawPolygon(QPolygonF{{x(e.t) - 4, 2}, {x(e.t) + 4, 2}, {x(e.t), 9}});
  }
  p->setPen(QPen(Qt::white, 1));
  p->drawLine(QPointF(x(s.cursor()), 0), QPointF(x(s.cursor()), r.bottom()));
}

HorizonItem::HorizonItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  connect(this, &HorizonItem::changed, this, [this] { update(); });
}

// Same instrument as the iPhone app, laid out on a 292-unit square.
void HorizonItem::paint(QPainter* p) {
  const double side = std::min(width(), height());
  p->translate(width() / 2, height() / 2);
  p->scale(side / 292, side / 292);
  p->save();
  QPainterPath dial;
  dial.addEllipse(QPointF(0, 0), 129, 129);
  p->setClipPath(dial);
  p->rotate(-roll_);
  p->translate(0, pitch_ * 4.2);
  p->fillRect(QRectF(-600, -600, 1200, 600), QColor("#3b78a8"));
  p->fillRect(QRectF(-600, 0, 1200, 600), QColor("#6b5138"));
  p->setPen(QPen(Qt::white, 2));
  p->drawLine(-600, 0, 600, 0);
  p->setFont(mono(11));
  for (int i = -16; i <= 16; ++i) {
    if (!i) continue;
    const double y = -i * 21, half = i % 2 ? 13 : 28;
    p->setPen(QPen(Qt::white, 1.5));
    p->drawLine(QPointF(-half, y), QPointF(half, y));
    if (i % 2) continue;
    const QString label = QString::number(std::abs(i) * 5);
    p->drawText(QRectF(-half - 30, y - 8, 25, 16), Qt::AlignRight | Qt::AlignVCenter, label);
    p->drawText(QRectF(half + 5, y - 8, 25, 16), Qt::AlignLeft | Qt::AlignVCenter, label);
  }
  p->restore();
  p->setPen(QPen(kLine, 1));
  p->setBrush(Qt::NoBrush);
  p->drawEllipse(QPointF(0, 0), 131, 131);
  const auto ray = [&](double degrees, double from, double to) {
    const double a = degrees / fd::kRadToDeg;
    p->drawLine(QPointF(std::sin(a) * from, -std::cos(a) * from), QPointF(std::sin(a) * to, -std::cos(a) * to));
  };
  p->setPen(QPen(kDim, 1.4));
  for (int i = -30; i <= 30; ++i) ray(i * 3, i % 5 ? 140 : 133, 144);
  p->setPen(QPen(Qt::white, 2));
  for (int a : {-60, -45, -30, -20, -10, 10, 20, 30, 45, 60}) ray(a, a % 30 ? 117 : 109, 125);
  p->setPen(Qt::NoPen);
  p->setBrush(kMain);
  p->drawPolygon(QPolygonF{{-7, -125}, {7, -125}, {0, -114}});
  p->drawEllipse(QPointF(0, 0), 4.5, 4.5);
  p->setPen(QPen(kMain, 5));
  for (int s : {-1, 1}) {
    p->drawLine(s * 87, 0, s * 35, 0);
    p->drawLine(s * 35, 0, s * 35, 13);
  }
}

TrackGeometry::TrackGeometry() {
  connect(this, &TrackGeometry::changed, this, &TrackGeometry::rebuild);
  connect(session(), &Session::frameChanged, this, &TrackGeometry::rebuild);
  rebuild();
}

std::vector<fd::Line> TrackGeometry::lines() const {
  const Session& s = *session();
  const fd::Vehicle* v = s.vehicleAt(vehicle_);
  if (!v) return {};
  const double from = s.viewStart(), to = from + s.window();
  std::vector<fd::Line> out;
  // At most 400 points, broken wherever the data has a gap.
  const auto add = [&](const auto& series, auto position) {
    const size_t lo = series.lower(from), hi = series.upper(to);
    const size_t step = std::max<size_t>(1, (hi - lo) / 400);
    double last = -1e18;
    for (size_t i = lo; i < hi; i += step) {
      if (series.t[i] - last > 1) out.emplace_back();
      last = series.t[i];
      out.back().push_back(position(series.v[i]));
    }
  };
  if (layer_ == Actual) add(v->odometry, [](const fd::Odometry& o) { return o.position; });
  if (layer_ == Reference) {
    add(v->reference, [](const fd::Vec3& p) { return p; });
    if (const auto* path = v->referencePath.at(s.cursor())) out.push_back(*path);
  }
  if (layer_ == Prediction)
    if (const auto* path = v->prediction.at(s.cursor(), 0.5)) out.push_back(*path);
  if (layer_ == Samples)
    if (const auto* paths = v->samples.at(s.cursor(), 0.5)) out = *paths;
  return out;
}

// Samples are thin lines. Everything else is a tube, so it stays visible from far away.
void TrackGeometry::rebuild() {
  constexpr int kSides = 6;
  const bool tube = layer_ != Samples;
  const fd::Vec3 shift = session()->offset(vehicle_);
  std::vector<float> vertices;
  std::vector<quint32> indices;
  QVector3D low(1e9f, 1e9f, 1e9f), high = -low;
  const auto vertex = [&](const QVector3D& p, const QVector3D& n) {
    vertices.insert(vertices.end(), {p.x(), p.y(), p.z(), n.x(), n.y(), n.z()});
    for (int k = 0; k < 3; ++k) low[k] = std::min(low[k], p[k]), high[k] = std::max(high[k], p[k]);
  };
  for (const fd::Line& line : lines()) {
    std::vector<QVector3D> points;
    for (const fd::Vec3& p : line) {
      const QVector3D q = toScene(p + shift);
      if (!p.finite() || (!points.empty() && (q - points.back()).lengthSquared() < 1e-8f)) continue;
      points.push_back(q);
    }
    if (points.size() < 2) continue;
    const quint32 base = quint32(vertices.size() / 6);
    for (size_t i = 0; i < points.size(); ++i) {
      if (!tube) {
        vertex(points[i], {0, 1, 0});
        if (i) indices.insert(indices.end(), {base + quint32(i) - 1, base + quint32(i)});
        continue;
      }
      const QVector3D along =
          (points[std::min(i + 1, points.size() - 1)] - points[i ? i - 1 : 0]).normalized();
      QVector3D side = QVector3D::crossProduct(along, {0, 1, 0});
      if (side.lengthSquared() < 1e-6f) side = QVector3D(1, 0, 0);
      side.normalize();
      const QVector3D up = QVector3D::crossProduct(side, along).normalized();
      for (int k = 0; k < kSides; ++k) {
        const float a = float(2 * M_PI * k / kSides);
        const QVector3D n = side * std::cos(a) + up * std::sin(a);
        vertex(points[i] + n * radius_, n);
        if (!i) continue;
        const quint32 now = base + quint32(i) * kSides, before = now - kSides;
        const quint32 k0 = quint32(k), k1 = quint32((k + 1) % kSides);
        indices.insert(indices.end(), {before + k0, before + k1, now + k1, before + k0, now + k1, now + k0});
      }
    }
  }
  if (indices.empty()) {  // Qt Quick 3D crashes on a mesh with no layout, so draw nothing visible
    vertex({}, {0, 1, 0});
    indices.assign(tube ? 3 : 2, 0);
  }
  clear();
  setStride(6 * sizeof(float));
  setVertexData(QByteArray(reinterpret_cast<const char*>(vertices.data()), qsizetype(vertices.size() * sizeof(float))));
  setIndexData(QByteArray(reinterpret_cast<const char*>(indices.data()), qsizetype(indices.size() * sizeof(quint32))));
  setPrimitiveType(tube ? PrimitiveType::Triangles : PrimitiveType::Lines);
  addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
  addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
  addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);
  setBounds(low, high);
  QQuick3DGeometry::update();
}

MapInstances::MapInstances() { connect(session(), &Session::frameChanged, this, &MapInstances::refresh); }

void MapInstances::refresh() {
  const fd::Dataset& data = session()->data();
  const size_t i = data.map.upper(session()->cursor());
  const std::pair<const void*, double> now{&data, i ? data.map.t[i - 1] : 0};
  if (now == shown_) return;
  shown_ = now;
  markDirty();
}

QByteArray MapInstances::getInstanceBuffer(int* count) {
  QByteArray buffer;
  int n = 0;
  if (const fd::MapCells* map = session()->data().map.at(session()->cursor(), 1e9)) {
    float low = 0, high = 0.1f;
    for (const fd::Vec3& p : map->cells) low = std::min(low, -p.z), high = std::max(high, -p.z);
    const float side = map->size * 0.0094f;  // the built-in cube is 100 units wide; leave a thin gap
    for (const fd::Vec3& p : map->cells) {
      const float up = (-p.z - low) / (high - low);
      const auto entry = calculateTableEntry(toScene(p), {side, side, side}, {}, QColor::fromHsvF(0.58f - 0.13f * up, 0.55f, 0.35f + 0.5f * up));
      buffer.append(reinterpret_cast<const char*>(&entry), sizeof entry);
      ++n;
    }
  }
  if (count) *count = n;
  return buffer;
}

CovarianceInstances::CovarianceInstances() {
  connect(session(), &Session::frameChanged, this, [this] { markDirty(); });
}

QByteArray CovarianceInstances::getInstanceBuffer(int* count) {
  QByteArray buffer;
  int n = 0;
  const fd::Vehicle* v = session()->current();
  if (const auto* all = v ? v->covariance.at(session()->cursor(), 0.5) : nullptr)
    for (const fd::Ellipsoid& e : *all) {
      if (e.steered != steered_) continue;
      const QVector3D at = toScene(e.centre + session()->offset(session()->vehicle()));
      // The built-in sphere has a radius of 50 units.
      const QVector3D a = toScene(e.axes[0]) / 50, b = toScene(e.axes[1]) / 50, c = toScene(e.axes[2]) / 50;
      InstanceTableEntry entry{};
      entry.row0 = {a.x(), b.x(), c.x(), at.x()};
      entry.row1 = {a.y(), b.y(), c.y(), at.y()};
      entry.row2 = {a.z(), b.z(), c.z(), at.z()};
      entry.color = {1, 1, 1, 1};
      buffer.append(reinterpret_cast<const char*>(&entry), sizeof entry);
      ++n;
    }
  if (count) *count = n;
  return buffer;
}
