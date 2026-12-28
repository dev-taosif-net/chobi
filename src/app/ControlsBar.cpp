// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ControlsBar.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QLabel>
#include <QPainter>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>

#include "app/GlassMenu.h"
#include "app/Icons.h"
#include "app/SeekSlider.h"
#include "app/Theme.h"
#include "core/TimeFormat.h"

namespace chobi {
namespace {

constexpr int kRowHeight = 56;
constexpr int kTwoRowHeight = 88;
constexpr int kOneRowMinWidth = 800;  // leaves a seek bar worth the name with h:mm:ss times
constexpr int kTinyWidth = 430;
constexpr int kMenuGap = 10;
constexpr int kMiniHeight = 44;
constexpr int kMiniTimeMinWidth = 340;  // narrower, the seek bar needs the room

QIcon icon(Glyph glyph) { return glyphIcon(glyph, theme::kText); }

QToolButton* makeButton(QWidget* parent) {
  auto* b = new QToolButton(parent);
  b->setProperty("round", true);
  b->setFocusPolicy(Qt::NoFocus);
  b->setAutoRaise(true);
  b->setIconSize({20, 20});
  return b;
}

void setTip(QToolButton* button, const QString& tip) {
  button->setToolTip(tip);
  button->setAccessibleName(tip);
}

// "−1:19:38 / 1:32:12" with the total, which never changes, dimmed.
class TimeLeftLabel final : public QLabel {
 public:
  using QLabel::QLabel;

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    const QString all = text();
    const qsizetype slash = all.indexOf(QLatin1String(" / "));
    const QString left = slash < 0 ? QString() : all.left(slash);
    const QString total = slash < 0 ? all : all.mid(slash);
    // Right-aligned, so the total stays put while the time left gets shorter.
    const int totalWidth = fontMetrics().horizontalAdvance(total);
    p.setPen(theme::kDimText);
    p.drawText(rect(), Qt::AlignRight | Qt::AlignVCenter, total);
    p.setPen(theme::kText);
    p.drawText(rect().adjusted(0, 0, -totalWidth, 0), Qt::AlignRight | Qt::AlignVCenter, left);
  }
};

// The text with every digit as '0'. Digits share one width in practically every UI font, so
// this measures the widest a time label gets for a given duration.
int reservedWidth(const QLabel* label, QString text) {
  for (QChar& c : text) {
    if (c.isDigit()) c = QLatin1Char('0');
  }
  return label->fontMetrics().horizontalAdvance(text);
}

QString speedText(double speed) {
  return QString::number(speed, 'g', 3) + QChar(0x00D7);  // "1.25×"
}

}  // namespace

ControlsBar::ControlsBar(QWidget* parent) : GlassPanel(parent) {
  playButton_ = makeButton(this);
  playButton_->setProperty("accent", true);
  playButton_->setIconSize({24, 24});
  positionLabel_ = new QLabel(this);
  positionLabel_->setFont(theme::font(14, QFont::Medium));
  positionLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  seekSlider_ = new SeekSlider(this);
  seekSlider_->setProperty("accent", true);
  remainingLabel_ = new TimeLeftLabel(this);
  remainingLabel_->setFont(theme::font(14, QFont::Medium));
  muteButton_ = makeButton(this);
  volumeSlider_ = new QSlider(Qt::Horizontal, this);
  volumeSlider_->setProperty("knob", 10);
  volumeSlider_->setFocusPolicy(Qt::NoFocus);
  volumeSlider_->setRange(0, 100);
  audioButton_ = makeButton(this);
  audioButton_->setIcon(icon(Glyph::AudioTrack));
  subtitleButton_ = makeButton(this);
  subtitleButton_->setIcon(icon(Glyph::Subtitles));
  speedButton_ = makeButton(this);
  speedButton_->setFont(theme::font(14, QFont::Medium));
  fullscreenButton_ = makeButton(this);
  settingsButton_ = makeButton(this);
  settingsButton_->setIcon(icon(Glyph::Settings));

  connect(playButton_, &QToolButton::clicked, this, &ControlsBar::playPauseClicked);
  connect(muteButton_, &QToolButton::clicked, this, &ControlsBar::muteClicked);
  connect(fullscreenButton_, &QToolButton::clicked, this, &ControlsBar::fullscreenClicked);
  connect(settingsButton_, &QToolButton::clicked, this, &ControlsBar::settingsClicked);
  connect(seekSlider_, &SeekSlider::seekRequested, this, &ControlsBar::seekRequested);
  connect(volumeSlider_, &QSlider::valueChanged, this,
          [this](int v) { emit volumeRequested(v); });

  retranslate();
  setPaused(true);
  setMuted(false);
  setVolume(100);
  setSpeed(1);
  setFullscreen(false);
  setDuration(0);
}

void ControlsBar::retranslate() {
  setTip(playButton_, tr("Play/Pause (Space)"));
  positionLabel_->setToolTip(tr("Time played"));
  remainingLabel_->setToolTip(tr("Time left / total length"));
  setTip(muteButton_, tr("Mute (M)"));
  volumeSlider_->setAccessibleName(tr("Volume"));
  setTip(audioButton_, tr("Audio track (A)"));
  setTip(subtitleButton_, tr("Subtitles (S)"));
  setTip(speedButton_, tr("Playback speed"));
  setTip(settingsButton_, tr("Settings"));
  updateFullscreenButton();
}

void ControlsBar::changeEvent(QEvent* event) {
  if (event->type() == QEvent::LanguageChange) retranslate();
  GlassPanel::changeEvent(event);
}

int ControlsBar::preferredHeight(int width) const {
  if (mini_) return kMiniHeight;
  return width >= kOneRowMinWidth ? kRowHeight : kTwoRowHeight;
}

void ControlsBar::resizeEvent(QResizeEvent* event) {
  GlassPanel::resizeEvent(event);
  if (mini_) {
    layoutMini();
  } else if (width() >= kOneRowMinWidth) {
    layoutRow();
  } else {
    layoutTwoRows();
  }
}

void ControlsBar::layoutRow() {
  setRadius(kRowHeight / 2.0);
  const int middle = kRowHeight / 2;
  const auto place = [middle](QWidget* w, int x, int width, int height) {
    w->setGeometry(x, middle - height / 2, width, height);
  };
  place(playButton_, 8, 40, 40);
  place(positionLabel_, 62, positionWidth_, 36);

  int right = width() - 9;
  const auto placeRight = [&](QWidget* w, int width, int gap) {
    right -= width;
    place(w, right, width, 36);
    right -= gap;
  };
  placeRight(settingsButton_, 36, 2);
  placeRight(fullscreenButton_, 36, 20);
  placeRight(speedButton_, 48, 2);
  placeRight(subtitleButton_, 36, 2);
  placeRight(audioButton_, 36, 20);
  placeRight(volumeSlider_, 84, 6);
  placeRight(muteButton_, 36, 20);
  placeRight(remainingLabel_, remainingWidth_, 14);
  const int left = 62 + positionWidth_ + 14;
  place(seekSlider_, left, right - left, 36);
}

void ControlsBar::layoutTwoRows() {
  setRadius(24);
  const int top = 24, bottom = 60;
  const auto place = [](QWidget* w, int x, int middle, int width, int height) {
    w->setGeometry(x, middle - height / 2, width, height);
  };
  place(positionLabel_, 18, top, positionWidth_, 28);
  place(remainingLabel_, width() - 18 - remainingWidth_, top, remainingWidth_, 28);
  const int seekLeft = 18 + positionWidth_ + 12;
  place(seekSlider_, seekLeft, top, width() - 18 - remainingWidth_ - 12 - seekLeft, 28);

  const bool tiny = width() < kTinyWidth;
  const int button = tiny ? 30 : 36;
  place(playButton_, 8, bottom, 40, 40);
  place(muteButton_, tiny ? 53 : 56, bottom, button, button);
  place(volumeSlider_, (tiny ? 53 : 56) + button + 4, bottom, tiny ? 40 : 72, button);

  int right = width() - 9;
  const auto placeRight = [&](QWidget* w, int width, int gap) {
    right -= width;
    place(w, right, bottom, width, button);
    right -= gap;
  };
  placeRight(settingsButton_, button, 2);
  placeRight(fullscreenButton_, button, tiny ? 2 : 8);
  placeRight(speedButton_, tiny ? 40 : 48, 2);
  placeRight(subtitleButton_, button, 2);
  placeRight(audioButton_, button, 0);
}

// Play, the seek bar, mute and the way back. The rest is a right-click or a key away.
void ControlsBar::layoutMini() {
  setRadius(kMiniHeight / 2.0);
  const int middle = kMiniHeight / 2;
  const auto place = [middle](QWidget* w, int x, int width, int height) {
    w->setGeometry(x, middle - height / 2, width, height);
  };
  place(playButton_, 6, 32, 32);
  int left = 46, right = width() - 7;
  const bool time = width() >= kMiniTimeMinWidth;
  positionLabel_->setVisible(time);
  if (time) {
    place(positionLabel_, left + 2, positionWidth_, 28);
    left += positionWidth_ + 12;
  }
  for (QToolButton* b : {fullscreenButton_, muteButton_}) {
    right -= 30;
    place(b, right, 30, 30);
    right -= 2;
  }
  place(seekSlider_, left, right - 4 - left, 28);
}

void ControlsBar::setMini(bool mini) {
  if (mini == mini_) return;
  mini_ = mini;
  if (mini) {
    const QList<QWidget*> kept{playButton_, seekSlider_, muteButton_, fullscreenButton_};
    for (QWidget* w : findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
      if (kept.contains(w) || w->isHidden()) continue;
      notInMini_ << w;
      w->hide();
    }
  } else {
    for (QWidget* w : std::exchange(notInMini_, {})) w->show();
  }
  updateFullscreenButton();
}

void ControlsBar::setMenus(GlassMenu* audio, GlassMenu* subtitles, GlassMenu* speed) {
  const auto attach = [this](QToolButton* button, GlassMenu* menu) {
    connect(button, &QToolButton::pressed, this, [this, button, menu] {
      if (menu->justClosed()) return;  // this click closed it
      // Centred on the button, clear of the whole bar.
      const QPoint corner = mapToGlobal(QPoint(button->x(), 0));
      menu->popupAbove(QRect(corner, QSize(button->width(), height())), kMenuGap);
    });
    // The menu takes the mouse, so the button never sees its release.
    connect(menu, &QMenu::aboutToHide, button, [button] { button->setDown(false); });
  };
  attach(audioButton_, audio);
  attach(subtitleButton_, subtitles);
  attach(speedButton_, speed);
}

void ControlsBar::setPaused(bool paused) {
  playButton_->setIcon(glyphIcon(paused ? Glyph::Play : Glyph::Pause, theme::kOnAccent));
}

void ControlsBar::setPosition(double seconds) {
  position_ = seconds;
  seekSlider_->setPosition(seconds);
  updateTimeLabels();
}

void ControlsBar::setDuration(double seconds) {
  duration_ = seconds;
  seekSlider_->setDuration(seconds);
  shownSecond_ = -1;
  updateTimeLabels();
  // Reserve the widest text up front (the times at the start or end of the video), so the
  // seek bar doesn't shift when e.g. 10:00 becomes 9:59.
  const QString widest = QString::fromStdString(core::formatTime(seconds, seconds >= 3600));
  positionWidth_ = reservedWidth(positionLabel_, widest) + 1;
  remainingWidth_ = reservedWidth(remainingLabel_, remainingText(0)) + 1;
  QResizeEvent relayout(size(), size());
  resizeEvent(&relayout);
}

void ControlsBar::updateTimeLabels() {
  const long long second = static_cast<long long>(std::floor(std::max(0.0, position_)));
  if (second == shownSecond_) return;  // text changes at most once per second
  shownSecond_ = second;
  positionLabel_->setText(QString::fromStdString(core::formatTime(position_, duration_ >= 3600)));
  remainingLabel_->setText(remainingText(position_));
}

QString ControlsBar::remainingText(double position) const {
  const std::string total = core::formatTime(duration_);
  if (duration_ <= 0) return QString::fromStdString(total);  // unknown length, e.g. a live stream
  return QString::fromStdString(core::formatRemaining(position, duration_, duration_ >= 3600) +
                                " / " + total);
}

void ControlsBar::setVolume(double volume) {
  const QSignalBlocker block(volumeSlider_);
  volumeSlider_->setValue(static_cast<int>(std::lround(volume)));
}

void ControlsBar::setMuted(bool muted) {
  muteButton_->setIcon(icon(muted ? Glyph::Muted : Glyph::Volume));
}

void ControlsBar::setSpeed(double speed) { speedButton_->setText(speedText(speed)); }

void ControlsBar::setFullscreen(bool fullscreen) {
  fullscreen_ = fullscreen;
  updateFullscreenButton();
}

void ControlsBar::updateFullscreenButton() {
  fullscreenButton_->setIcon(
      icon(!mini_ && fullscreen_ ? Glyph::ExitFullscreen : Glyph::Fullscreen));
  setTip(fullscreenButton_, mini_         ? tr("Leave the mini player (I)")
                            : fullscreen_ ? tr("Exit fullscreen (F)")
                                          : tr("Fullscreen (F)"));
}

bool ControlsBar::isInteracting() const {
  return seekSlider_->isSliderDown() || volumeSlider_->isSliderDown();
}

bool ControlsBar::isSeeking() const { return seekSlider_->isSliderDown(); }

}  // namespace chobi
