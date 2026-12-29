// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/TitleBarColorLinux.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QEvent>
#include <QGuiApplication>
#include <QTimer>
#include <QWindow>

namespace chobi {
namespace {

const QString kPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kSettings = QStringLiteral("org.freedesktop.portal.Settings");
const QString kChanged = QStringLiteral("SettingChanged");
const QString kAppearance = QStringLiteral("org.freedesktop.appearance");
const QString kColorScheme = QStringLiteral("color-scheme");
const QString kName = QStringLiteral("DarkTitleBar");
constexpr uint kPreferDark = 1;

// Qt's title bar takes its colour from the desktop's setting, and from every message about a change
// of it. This sends Chobi, and nobody else, a message that says dark.
class DarkTitleBar final : public QObject {
  Q_OBJECT

 public:
  explicit DarkTitleBar(QWindow* window) : QObject(window), window_(window) {
    window->installEventFilter(this);
    QDBusConnection::sessionBus().connect(QString(), kPath, kSettings, kChanged, this,
                                          SLOT(onChanged(QString, QString, QDBusVariant)));
  }

  // Whether the window has a title bar shows in its margins, which are there before its first picture.
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() == QEvent::Expose || event->type() == QEvent::Resize) {
      const bool has = window_->frameMargins().top() > 0;
      // A new title bar asks the desktop for its colour, but only in the next round of the event loop,
      // and shows light until then. By waiting as it does, this comes after it.
      if (has && !hasTitleBar_) QTimer::singleShot(0, this, &DarkTitleBar::darken);
      hasTitleBar_ = has;
    }
    return QObject::eventFilter(watched, event);
  }

 private slots:
  void onChanged(const QString& group, const QString& key, const QDBusVariant& value) {
    if (group == kAppearance && key == kColorScheme && value.variant().toUInt() != kPreferDark) {
      sayDark();
    }
  }

 private:
  void darken() {
    sayDark();
    // Our question comes after the title bar's own, and so does the answer: dark has the last word.
    QDBusMessage ask = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"), kPath, kSettings,
        QStringLiteral("ReadAll"));
    ask << QStringList{kAppearance};
    auto* answer =
        new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this, answer] {
      answer->deleteLater();
      sayDark();
    });
  }

  static void sayDark() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    QDBusMessage dark =
        QDBusMessage::createTargetedSignal(bus.baseService(), kPath, kSettings, kChanged);
    dark << kAppearance << kColorScheme << QVariant::fromValue(QDBusVariant(kPreferDark));
    bus.send(dark);
  }

  QWindow* window_;
  bool hasTitleBar_ = false;
};

}  // namespace

void darkenQtTitleBar(QWindow* window) {
  if (!window || !QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) return;
  if (window->findChild<QObject*>(kName, Qt::FindDirectChildrenOnly)) return;
  (new DarkTitleBar(window))->setObjectName(kName);
}

}  // namespace chobi

#include "TitleBarColorLinux.moc"
