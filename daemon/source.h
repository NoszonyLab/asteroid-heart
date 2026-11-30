// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include "types.h"

// The sensors
class Source : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    // dark: goes on with the display off
    virtual void heart(bool on, bool dark) = 0;
    virtual void accelerometer(bool on) = 0;
    virtual void steps(bool on) = 0;
    virtual void reset() {} // the heart sensor does not answer: forget it

Q_SIGNALS:
    void sample(const heart::Sample &sample);
    void acceleration(double g);
    void step();
    void restarted(); // what was on has to be turned on again
};

// Wakes the watch, and keeps it awake
class Alarm : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    virtual void set(int64_t at, bool awake) = 0; // 0: none

Q_SIGNALS:
    void fired();
};
