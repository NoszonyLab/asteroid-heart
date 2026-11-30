// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace heart {

// All times are ms of CLOCK_BOOTTIME unless they are called utc.

enum Quality : uint8_t { NoContact, Unreliable, Low, Medium, High };

struct Sample {
    int64_t t = 0;
    uint8_t bpm = 0; // 0: none
    uint8_t quality = NoContact;

    bool usable() const { return bpm > 0 && quality >= Low; }
    bool good() const { return bpm > 0 && quality >= Medium; }
};

// Why there are readings, or why there are none. Stored: do not renumber.
enum class State : uint8_t {
    Off = 0,
    Measuring = 1,
    Between = 2, // two readings
    OffWrist = 3,
    Charging = 4,
    Night = 5,
    SensorError = 6,
    NotRunning = 7,
    NoSpace = 8,
    NoReading = 9, // the sensor answers, and finds nothing
};

} // namespace heart
