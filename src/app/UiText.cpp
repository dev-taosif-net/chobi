// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/UiText.h"

#include <cstring>

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

#include "app/Theme.h"
#include "core/Text.h"

namespace chobi {
namespace {

class TableTranslator final : public QTranslator {
 public:
  using QTranslator::QTranslator;

  bool isEmpty() const override { return false; }  // or Qt wouldn't ask

  QString translate(const char* context, const char* text, const char*, int) const override {
    // Not Qt's own dialogs: a few words of theirs are in the table too, and half a translation is
    // worse than none.
    if (!context || std::strncmp(context, "chobi::", 7) != 0) return {};
    return QString::fromStdString(core::translation(text));
  }
};

}  // namespace

void applyUiLanguage(const QString& setting) {
  const QStringList system = QLocale::system().uiLanguages();
  const core::UiLanguage language = core::uiLanguageFor(
      setting.toStdString(), system.isEmpty() ? std::string() : system.first().toStdString());
  if (language == core::uiLanguage()) return;
  static QTranslator* const translator = new TableTranslator(QCoreApplication::instance());
  core::setUiLanguage(language);
  // Either one tells every widget.
  if (language == core::UiLanguage::English) {
    QCoreApplication::removeTranslator(translator);
  } else {
    theme::loadBanglaFont();
    QCoreApplication::installTranslator(translator);
  }
}

}  // namespace chobi
