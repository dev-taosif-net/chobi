// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>

namespace chobi {

// Where PipeWire doesn't run, asking for it can hang mpv, and with it Chobi, for good: libpipewire
// sometimes misses that it should stop the thread it has just started. mpv asks whenever it opens
// the sound or lists the devices. So this keeps libpipewire from starting that thread if nobody
// answers; mpv then goes on to PulseAudio or ALSA, as it would anyway.
//
// Sets an environment variable: call it first thing in main(), before there are other threads.
void avoidMissingPipeWire(const QByteArray& systemFolder = "/run/pipewire");

}  // namespace chobi
