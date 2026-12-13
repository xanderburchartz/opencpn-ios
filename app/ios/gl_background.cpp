// Hold back resize events of OpenGL widgets while the app is not active.
//
// TestFlight build 5 crashed with the app in the background (crash report 24 nov 2026,
// iPhone 17 Pro Max): iOS lays out the view again in the background (rotating or putting
// down the phone, app switcher snapshot), the chart canvas (a QOpenGLWidget) gets a resize
// event and recreates its framebuffers, but iOS allows no OpenGL in the background, the
// context cannot be made current and Qt dereferences a null QOpenGLContext
// (QOpenGLWidgetPrivate::recreateFbos > initializeOpenGLFunctions). Reproduced in the
// simulator with HOME and two rotations.
//
// While the application is not active, resize events for QOpenGLWidgets are dropped and
// the widget is remembered. When the app becomes active again, each remembered widget gets
// one resize event with its current size, so the framebuffers match the final geometry.
//
// And one resize event that Qt loses (OCI-160). A widget that is resized while hidden gets its
// event just before it is shown; when its handler resizes it once more, Qt forgets that second
// size: the mark for it is taken away after the handler. radar_pi's window on an iPhone went from
// 134 to 256 pt wide that way and kept a framebuffer of 134: drawn wider than it is, its right
// side cut off and the red night filter over the left half only. So: once it shows, a GL widget
// with another size than in its last resize event gets one with its size.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QOpenGLWidget>
#include <QPointer>
#include <QResizeEvent>
#include <QTimer>
#include <vector>

namespace {

class GlBackgroundFilter : public QObject {
public:
  explicit GlBackgroundFilter(QObject* parent) : QObject(parent) {
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState st) {
              if (st == Qt::ApplicationActive) Replay();
            });
  }

  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() == QEvent::Show) {
      if (auto* gl = qobject_cast<QOpenGLWidget*>(obj))
        if (gl->property(kGiven).isValid() && gl->property(kGiven).toSize() != gl->size())
          QTimer::singleShot(0, gl, [gl] {
            if (gl->property(kGiven).toSize() == gl->size()) return;
            QResizeEvent re(gl->size(), gl->property(kGiven).toSize());
            QCoreApplication::sendEvent(gl, &re);
            gl->update();
          });
      return false;
    }
    if (ev->type() != QEvent::Resize) return false;
    if (auto* gl = qobject_cast<QOpenGLWidget*>(obj))
      gl->setProperty(kGiven, static_cast<QResizeEvent*>(ev)->size());
    if (m_replaying) return false;
    if (QGuiApplication::applicationState() == Qt::ApplicationActive) return false;
    auto* gl = qobject_cast<QOpenGLWidget*>(obj);
    if (!gl) return false;
    for (const auto& p : m_pending)
      if (p == gl) return true;
    m_pending.emplace_back(gl);
    return true;  // dropped; replayed in Replay()
  }

private:
  void Replay() {
    std::vector<QPointer<QOpenGLWidget>> pending;
    pending.swap(m_pending);
    m_replaying = true;
    for (const auto& p : pending) {
      if (!p) continue;
      QResizeEvent re(p->size(), QSize(-1, -1));
      QCoreApplication::sendEvent(p.data(), &re);
      p->update();
    }
    m_replaying = false;
  }

  static constexpr const char* kGiven = "ocpnios_gl_size";  // of the last resize event
  std::vector<QPointer<QOpenGLWidget>> m_pending;
  bool m_replaying = false;
};

void InstallGlBackgroundFilter() {
  QCoreApplication* app = QCoreApplication::instance();
  if (!app || !qGuiApp) return;
  app->installEventFilter(new GlBackgroundFilter(app));
}

}  // namespace

// Runs once the QApplication exists (wxApp creates it in wxEntry).
Q_COREAPP_STARTUP_FUNCTION(InstallGlBackgroundFilter)
