// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/SettingsDialog.h"

#include <QActionGroup>
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include "app/GlassMenu.h"
#include "app/Icons.h"
#include "app/Theme.h"

namespace chobi {
namespace {

constexpr int kWidth = 480;
constexpr int kMargin = 24;

QCheckBox* makeSwitch(QWidget* parent, const char* name, const QString& text, bool on) {
  auto* box = new QCheckBox(text, parent);
  box->setObjectName(QLatin1String(name));
  box->setFont(theme::font(14, QFont::Medium));
  box->setChecked(on);
  return box;
}

QPushButton* makeButton(QWidget* parent, const char* name, const QString& text) {
  auto* button = new QPushButton(text, parent);
  button->setObjectName(QLatin1String(name));
  button->setAutoDefault(false);
  return button;
}

QLabel* makeNote(QWidget* parent, int pixelSize, const QString& text) {
  auto* note = new QLabel(text, parent);
  note->setFont(theme::font(pixelSize));
  QPalette palette = note->palette();
  palette.setColor(QPalette::WindowText, theme::kDimText);
  note->setPalette(palette);
  return note;
}

QWidget* makeRule(QWidget* parent) {
  auto* rule = new QFrame(parent);
  rule->setFixedHeight(1);
  rule->setAutoFillBackground(true);
  QPalette palette = rule->palette();
  palette.setColor(QPalette::Window, theme::kLine);
  rule->setPalette(palette);
  return rule;
}

}  // namespace

SettingsDialog::SettingsDialog(const AppSettings& current, const SettingsOffers& offers,
                               QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
  setAttribute(Qt::WA_TranslucentBackground);
  setWindowTitle(tr("Settings"));
  setObjectName(QStringLiteral("SettingsDialog"));

  auto* title = new QLabel(tr("Settings"), this);
  title->setFont(theme::font(20, QFont::Medium));
  auto* close = new QToolButton(this);
  close->setObjectName(QStringLiteral("closeSettings"));
  close->setProperty("round", true);
  close->setIcon(glyphIcon(Glyph::Close, theme::kText));
  close->setIconSize({20, 20});
  close->setFixedSize(36, 36);
  close->setToolTip(tr("Close"));
  close->setAccessibleName(tr("Close"));
  close->setFocusPolicy(Qt::NoFocus);
  connect(close, &QToolButton::clicked, this, &QDialog::reject);

  resume_ = makeSwitch(this, "resumePlayback", tr("Resume videos from where you stopped"),
                       current.resumePlayback);
  hint_ =
      makeNote(this, 13,
               tr("A position is saved after 30 seconds of watching, and found again if the video "
                  "is renamed "
                  "or moved. It is forgotten when the video is watched to the end or not watched "
                  "for 7 days. What you set for one video comes back with it."));
  hint_->setWordWrap(true);
  hint_->setFixedWidth(kWidth - 2 * kMargin - 62);  // clear of the switches' column
  hint_->setFixedHeight(hint_->heightForWidth(hint_->width()));
  auto* forget = makeButton(this, "forgetPositions", tr("Forget saved positions"));
  connect(forget, &QPushButton::clicked, this, [this, forget] {
    emit forgetPositionsRequested();
    forget->setEnabled(false);
    forget->setText(tr("Saved positions forgotten"));
  });

  showUnfinished_ = makeSwitch(this, "showUnfinished",
                               tr("Show unfinished videos on the start screen"),
                               current.showUnfinished);
  showUnfinished_->setEnabled(current.resumePlayback);  // there is nothing to show without it
  connect(resume_, &QCheckBox::toggled, showUnfinished_, &QWidget::setEnabled);

  autoPlayNext_ = makeSwitch(this, "autoPlayNext", tr("Play the next episode automatically"),
                             current.autoPlayNext);
  seekPreview_ = makeSwitch(this, "seekPreview", tr("Show a preview picture over the seek bar"),
                            current.seekPreview);
  rememberVolume_ = makeSwitch(this, "rememberVolume",
                               tr("Remember volume level for the next video"),
                               current.rememberVolume);

  auto* updates = new QWidget(this);
  checkForUpdates_ = makeSwitch(updates, "checkForUpdates",
                                tr("Check for updates automatically (once a day)"),
                                current.checkForUpdates);
  auto* checkNow = makeButton(updates, "checkNow", tr("Check now"));
  connect(checkNow, &QPushButton::clicked, this, &SettingsDialog::checkNowRequested);
  auto* updatesLayout = new QVBoxLayout(updates);
  updatesLayout->setContentsMargins(0, 0, 0, 0);
  updatesLayout->setSpacing(0);
  updatesLayout->addWidget(makeRule(updates));
  updatesLayout->addSpacing(15);
  updatesLayout->addWidget(checkForUpdates_);
  updatesLayout->addSpacing(10);
  updatesLayout->addWidget(checkNow, 0, Qt::AlignLeft);
  updatesLayout->addSpacing(16);
  updates->setVisible(offers.updates);

  // What Linux desktops leave to the program or the user.
  auto* desktop = new QWidget(this);
  auto* desktopLayout = new QVBoxLayout(desktop);
  desktopLayout->setContentsMargins(0, 0, 0, 0);
  desktopLayout->setSpacing(0);
  desktopLayout->addWidget(makeRule(desktop));
  desktopLayout->addSpacing(15);
  appEntry_ = makeSwitch(desktop, "appEntry", tr("Show Chobi in the app menu and in “Open with”"),
                         offers.appEntry.value_or(false));
  appEntry_->setVisible(offers.appEntry.has_value());
  desktopLayout->addWidget(appEntry_);
  if (offers.appEntry && offers.aboveOnWayland) desktopLayout->addSpacing(14);
  aboveOnWayland_ = makeSwitch(desktop, "aboveOnWayland", tr("Allow always on top"),
                               current.aboveOnWayland);
  aboveOnWayland_->setVisible(offers.aboveOnWayland);
  desktopLayout->addWidget(aboveOnWayland_);
  if (offers.aboveOnWayland) {
    auto* why = makeNote(desktop, 13,
                         tr("For the mini player too. Uses XWayland from the next start."));
    why->setWordWrap(true);
    why->setFixedWidth(kWidth - 2 * kMargin - 62);
    why->setFixedHeight(why->heightForWidth(why->width()));
    desktopLayout->addSpacing(4);
    desktopLayout->addWidget(why);
  }
  desktopLayout->addSpacing(15);
  desktop->setVisible(offers.appEntry || offers.aboveOnWayland);

  auto* version = makeNote(
      this, 12, tr("Chobi %1 · Made by Taosif Bin Murtaza").arg(QStringLiteral(CHOBI_VERSION)));
  auto* cancel = makeButton(this, "cancel", tr("Cancel"));
  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  auto* ok = makeButton(this, "ok", tr("OK"));
  ok->setDefault(true);
  connect(ok, &QPushButton::clicked, this, &QDialog::accept);

  auto* header = new QHBoxLayout;
  header->addWidget(title, 1);
  header->addWidget(close);
  auto* footer = new QHBoxLayout;
  footer->setSpacing(8);
  footer->addWidget(version, 1);
  footer->addWidget(cancel);
  footer->addWidget(ok);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(kMargin, 16, kMargin, 18);
  layout->setSpacing(0);
  header->setContentsMargins(0, 0, -8, 0);
  layout->addLayout(header);
  layout->addSpacing(14);
  layout->addWidget(resume_);
  layout->addSpacing(4);
  layout->addWidget(hint_);
  layout->addSpacing(12);
  layout->addWidget(showUnfinished_);
  layout->addSpacing(14);
  layout->addWidget(forget, 0, Qt::AlignLeft);
  layout->addSpacing(16);
  layout->addWidget(makeRule(this));
  layout->addSpacing(15);
  layout->addWidget(autoPlayNext_);
  layout->addSpacing(14);
  layout->addWidget(rememberVolume_);
  layout->addSpacing(14);
  layout->addWidget(seekPreview_);
  layout->addSpacing(15);
  layout->addWidget(makeRule(this));
  layout->addSpacing(10);
  layout->addWidget(makeLanguageRow());
  layout->addSpacing(10);
  chooseLanguage(current.uiLanguage);
  layout->addWidget(desktop);
  layout->addWidget(updates);
  layout->addWidget(makeRule(this));
  layout->addSpacing(16);
  layout->addLayout(footer);
  setFixedWidth(kWidth);
  resume_->setFocus();  // Tab order starts at the first switch
  if (const QScreen* on = parent ? parent->screen() : screen()) {
    fitInto(on->availableGeometry().height() - 48);  // Wayland doesn't tell how high the panel is
  }
}

void SettingsDialog::fitInto(int height) {
  if (sizeHint().height() <= height) return;
  resume_->setToolTip(QStringLiteral("<qt>%1</qt>").arg(hint_->text()));  // rich text wraps
  hint_->hide();
}

QWidget* SettingsDialog::makeLanguageRow() {
  auto* row = new QWidget(this);
  auto* name = new QLabel(tr("Language"), row);
  name->setFont(theme::font(14, QFont::Medium));
  languageButton_ = makeButton(row, "language", {});
  connect(languageButton_, &QPushButton::clicked, this, [this] {
    GlassMenu menu(this);
    auto* group = new QActionGroup(&menu);
    // Each in its own language, so that nobody gets lost in one they can't read.
    for (const auto& [text, language] :
         {std::pair{tr("As in the system"), QString()},
          std::pair{QStringLiteral("English"), QStringLiteral("en")},
          std::pair{QStringLiteral("বাংলা"), QStringLiteral("bn")}}) {
      QAction* action = menu.addAction(text);
      action->setCheckable(true);
      action->setChecked(language == language_);
      group->addAction(action);
      connect(action, &QAction::triggered, this,
              [this, language = language] { chooseLanguage(language); });
    }
    menu.exec(languageButton_->mapToGlobal(QPoint(0, languageButton_->height() + 4)));
  });
  auto* layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(name, 1);
  layout->addWidget(languageButton_);
  return row;
}

void SettingsDialog::chooseLanguage(const QString& language) {
  language_ = language;
  languageButton_->setText(language == QLatin1String("en")   ? QStringLiteral("English")
                           : language == QLatin1String("bn") ? QStringLiteral("বাংলা")
                                                             : tr("As in the system"));
  languageButton_->setAccessibleName(tr("Language") + QStringLiteral(": ") +
                                     languageButton_->text());
}

void SettingsDialog::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  theme::paintGlass(&painter, rect(), kRadius, theme::kDialogTint);
}

void SettingsDialog::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
  QDialog::mousePressEvent(event);
}

AppSettings SettingsDialog::settings(AppSettings base) const {
  base.resumePlayback = resume_->isChecked();
  base.showUnfinished = showUnfinished_->isChecked();
  base.autoPlayNext = autoPlayNext_->isChecked();
  base.rememberVolume = rememberVolume_->isChecked();
  base.seekPreview = seekPreview_->isChecked();
  base.uiLanguage = language_;
  base.checkForUpdates = checkForUpdates_->isChecked();
  base.aboveOnWayland = aboveOnWayland_->isChecked();
  return base;
}

bool SettingsDialog::wantsAppEntry() const { return appEntry_->isChecked(); }

}  // namespace chobi
