// Keyboard focus on the chart canvas, not on its OpenGL child.
//
// A tap on the chart gives Qt focus to the widget under the finger: the OpenGL widget
// (glChartCanvas) inside the ChartCanvas. OpenCPN expects the ChartCanvas itself to have
// the focus: ChartCanvas::RebuildTideSelectList and RebuildCurrentSelectList return early
// when `this != wxWindow::FindFocus()`, so no tide or current station could be selected and
// a double tap on a station did not open the tide window (measured 28 Nov 2026 with lldb:
// FindFocus() was the glChartCanvas). When an OpenGL widget gets the focus, it is handed to
// the wx window that holds it, as on the desktop.
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QOpenGLWidget>
#include <QPointer>
#include <QTimer>

#include <wx/weakref.h>
#include <wx/window.h>

namespace {

class GlFocusFilter : public QObject {
public:
  using QObject::QObject;

  bool eventFilter(QObject* obj, QEvent* ev) override {
    if (ev->type() != QEvent::FocusIn) return false;
    auto* gl = qobject_cast<QOpenGLWidget*>(obj);
    if (!gl) return false;
    wxWindow* w = wxWindow::QtRetrieveWindowPointer(gl);
    wxWindow* holder = w ? w->GetParent() : nullptr;
    if (!holder || holder->IsTopLevel()) return false;
    // After this event: Qt is still handing the focus to the OpenGL widget.
    wxWeakRef<wxWindow> wh(holder);
    QTimer::singleShot(0, gl, [wh]() {
      if (wh && wxWindow::FindFocus() != wh.get()) wh->SetFocus();
    });
    return false;
  }
};

void InstallGlFocusFilter() {
  QCoreApplication* app = QCoreApplication::instance();
  if (!app || !qGuiApp) return;
  app->installEventFilter(new GlFocusFilter(app));
}

}  // namespace

// Runs once the QApplication exists (wxApp creates it in wxEntry).
Q_COREAPP_STARTUP_FUNCTION(InstallGlFocusFilter)
