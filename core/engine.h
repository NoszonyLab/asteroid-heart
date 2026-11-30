// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "types.h"

namespace heart {

enum class Mode { Off, Ride, Every10, Every5, Every1, Active, Always };
enum class NightMode { Same, Off, Every10 };

struct Settings {
    Mode mode = Mode::Every10;
    int nightFrom = -1, nightTo = -1; // minutes of the day, -1: no night
    NightMode night = NightMode::Same;
};

// What the engine wants to happen
class Host
{
public:
    virtual ~Host() = default;
    // dark: goes on with the display off
    virtual void sensor(bool on, bool dark) = 0;
    virtual void accelerometer(bool on) = 0;
    virtual void steps(bool on) = 0;
    // Wakes the watch; 0: not at all. Awake: the watch must not sleep until then
    virtual void alarm(int64_t at, bool awake) = 0;
    virtual void state(int64_t t, State state) = 0;
    virtual void store(const Sample &sample) = 0;
    virtual int minute() = 0; // of the local day, -1 if the clock is not set
};

// When the sensor runs. It has no clock and no timers: it is told the time.
class Engine
{
public:
    explicit Engine(Host &host);

    void setSettings(const Settings &settings, int64_t now);
    void setDisplay(bool on, int64_t now);
    void setCharging(bool charging, int64_t now);
    void setRide(bool ride, int64_t now);
    void setWatched(bool watched, int64_t now); // somebody looks at live values, with the display on
    void sample(const Sample &sample, int64_t now);
    void acceleration(double g, int64_t now);
    void step(int64_t now);
    void silent(int64_t now); // no sample for a while, awake
    void restarted(int64_t now); // the sensor has to be started again
    void tick(int64_t now);

    bool sensorOn() const { return m_sensor; }
    bool recording() const { return m_recording; }
    State state() const { return m_state; }

    static constexpr int64_t kReading = 30000; // the longest
    static constexpr int64_t kSettle = 10000; // the longest wait for stillness
    static constexpr int64_t kStill = 2000; // of stillness
    static constexpr double kStillG = 0.06; // not measured: what moves less is still
    static constexpr int kGood = 3; // readings in a row
    static constexpr int64_t kAway = 60000; // without contact, or without a heart rate
    static constexpr int64_t kAhead = 5000; // what is later than that is no time
    static constexpr int64_t kRetry = 600000;
    static constexpr int64_t kGlance = 60000; // the display does not start readings more often
    static constexpr int64_t kActive = 600000; // after steps or the display
    static constexpr int64_t kSilence = 30000;

private:
    enum class Phase { Idle, Settling, Reading, Streaming };
    enum class Want { Nothing, Readings, Stream };

    Want want(int64_t now);
    bool night() const;
    int64_t interval() const;
    bool looked() const { return m_watched && m_display; }
    void update(int64_t now);
    void enter(Phase phase, int64_t now);
    void finishReading(int64_t now);
    void setState(State state, int64_t now);
    void arm(int64_t now);

    Host &m_host;
    Settings m_settings;
    bool m_display = true, m_charging = false, m_ride = false, m_watched = false;

    Phase m_phase = Phase::Idle;
    State m_state = State::NotRunning;
    State m_why = State::Off; // why nothing is wanted
    bool m_recording = false, m_every10 = false;
    bool m_sensor = false, m_dark = false, m_accel = false, m_steps = false;
    bool m_away = false; // off the wrist, the sensor stays off until m_due
    int64_t m_since = 0; // the phase
    int64_t m_due = 0; // the next reading
    int64_t m_retry = 0; // a stream off the wrist, or with a silent sensor
    int64_t m_glance = -kGlance;
    int64_t m_activeUntil = 0;
    int64_t m_started = 0; // the sensor
    int64_t m_nothing = 0; // the first of a row without a heart rate, 0: there is one
    int64_t m_stillSince = 0;
    double m_lastG = 0;
    int m_goodInRow = 0;
    int m_failures = 0;
    bool m_anySample = false, m_anyContact = false, m_anyRate = false;
    bool m_contact = false; // in the row without a heart rate
    int64_t m_alarm = -1;
    bool m_awake = false;
};

} // namespace heart
