// Latitude and longitude as separate boxes with the number pad (position_field_ios.cpp, OCI-148).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>

#include <QPointer>
#include <QString>
#include <QVector>
#include <QWidget>

class QLineEdit;

// The middle of the chart.
bool ocpnios_ChartMiddle(double* lat, double* lon);

class ocpnios_PositionBlock : public QWidget {
 public:
  explicit ocpnios_PositionBlock(QWidget* parent);

  // The position shown; `maxLat`: the largest latitude taken.
  void Set(double lat, double lon);
  void SetAxis(int axis, double v);  // 0 latitude, 1 longitude
  void SetMaxLat(int d) { m_maxLat = d; }
  void SetReadOnly(bool on);
  void SetPad(int px) { m_pad = px; }
  // False while a box holds something that is no position: the reason stands under it.
  bool Valid() const;
  // The value of an axis: exactly the one set, as long as its boxes are not changed.
  double Value(int axis) const;
  bool Edited(int axis) const { return m_a[axis].edited; }
  // The box with the fault, or the first one, with the keyboard.
  void FocusFault();
  void FocusFirst();
  // The first box with the keyboard once the sheet is there, on an iPhone.
  void StartTyping();

  // After a change by the user, of that axis, also when it is not valid (yet).
  std::function<void(int axis)> changed;
  // The height it needs changed (a reason came or went).
  std::function<void(int h)> resized;

  int HeightFor(int w) const;

  // The bar above the number pad (number_pad.mm).
  bool CanStep(int by) const;
  void Step(int by);
  void Paste();

 protected:
  void paintEvent(QPaintEvent*) override;
  void resizeEvent(QResizeEvent*) override;
  void showEvent(QShowEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
  bool eventFilter(QObject* o, QEvent* e) override;

 private:
  struct Axis {
    double set = 0;       // as given
    bool neg = false;     // S or W
    bool edited = false;  // a box or the side was changed
    bool boxes = false;   // a box was changed
    QVector<QLineEdit*> box;
    QVector<QString> sign;  // after each box
    QVector<QRect> signAt;
    QRect label, side, fault;
    QString reason;
  };
  Axis m_a[2];
  int m_pad = 16;  // the text to the edge
  int m_format = 0, m_maxLat = 90, m_h = 0, m_look = -1, m_text = 0;
  bool m_fresh = false;  // the next digit replaces what the box has
  bool m_readOnly = false;
  QPoint m_press;

  void Build();
  void Fill(int axis);
  void Restyle();
  int Arrange(int w, bool place);
  void Typed(int axis, int i);
  void Check(int axis);
  double FromBoxes(int axis) const;
  bool Find(QObject* o, int* axis, int* i) const;
  void Focus(QLineEdit* le);
  void Height();
};
