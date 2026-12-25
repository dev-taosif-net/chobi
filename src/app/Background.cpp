// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Background.h"

#include <QThreadPool>

namespace chobi::background {

QThreadPool& saves() {
  static QThreadPool pool;
  static const bool once = [] {
    pool.setMaxThreadCount(1);
    return true;
  }();
  (void)once;
  return pool;
}

QThreadPool& lookups() {
  static QThreadPool pool;
  return pool;
}

QThreadPool& checks() {
  static QThreadPool pool;
  static const bool once = [] {
    pool.setMaxThreadCount(8);  // they mostly wait, whatever the number of cores
    return true;
  }();
  (void)once;
  return pool;
}

QThreadPool& pictures() {
  static QThreadPool pool;
  return pool;
}

}  // namespace chobi::background
