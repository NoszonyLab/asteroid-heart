// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace heart {

Engine::Engine(Host &host)
    : m_host(host)
{
}

bool Engine::night() const
{
    if (m_settings.nightFrom < 0 || m_settings.nightTo < 0 || m_settings.nightFrom == m_settings.nightTo)
        return false;
    const int m = m_host.minute();
    if (m < 0)
        return false;
    if (m_settings.nightFrom < m_settings.nightTo)
        return m >= m_settings.nightFrom && m < m_settings.nightTo;
    return m >= m_settings.nightFrom || m < m_settings.nightTo;
}

int64_t Engine::interval() const
{
    if (m_every10)
        return 600000;
    switch (m_settings.mode) {
    case Mode::Every1:
        return 60000;
    case Mode::Every5:
        return 300000;
    default:
        return 600000;
    }
}

Engine::Want Engine::want(int64_t now)
{
    const bool mode = m_settings.mode != Mode::Off && m_settings.mode != Mode::Ride;
    m_recording = false;
    m_every10 = false;
    m_why = State::Off;

    Want w = Want::Nothing;
    if (m_ride && m_settings.mode != Mode::Off) {
        m_recording = true;
        w = Want::Stream;
    } else if (mode && m_charging) {
        m_why = State::Charging;
    } else if (mode) {
        const bool night = this->night();
        if (night && m_settings.night == NightMode::Off) {
            m_why = State::Night;
        } else {
            m_recording = true;
            m_every10 = night && m_settings.night == NightMode::Every10;
            if (m_every10)
                w = Want::Readings;
            else if (m_settings.mode == Mode::Always)
                w = Want::Stream;
            else if (m_settings.mode == Mode::Active)
                w = now < m_activeUntil || m_display ? Want::Stream : Want::Readings;
            else
                w = Want::Readings;
        }
    }
    return looked() ? Want::Stream : w;
}

void Engine::setState(State state, int64_t now)
{
    if (state == m_state)
        return;
    m_state = state;
    m_host.state(now, state);
}

void Engine::enter(Phase phase, int64_t now)
{
    m_phase = phase;
    m_since = now;
    const bool sensor = phase == Phase::Reading || phase == Phase::Streaming;
    // What is only looked at ends with the display
    const bool dark = sensor && m_recording;
    if (sensor != m_sensor || (sensor && dark != m_dark)) {
        if (sensor && !m_sensor) {
            m_started = now;
            m_nothing = 0;
            m_goodInRow = 0;
            m_anySample = m_anyContact = m_anyRate = m_contact = false;
        }
        m_sensor = sensor;
        m_dark = dark;
        m_host.sensor(sensor, dark);
    }
    const bool accel = phase == Phase::Settling;
    if (accel != m_accel) {
        m_accel = accel;
        m_stillSince = 0;
        m_host.accelerometer(accel);
    }
}

void Engine::finishReading(int64_t now)
{
    const bool away = m_anySample && !m_anyRate, error = !m_anySample;
    m_due = std::max(now, m_started + (away ? std::max(interval(), kRetry) : interval()));
    m_away = away;
    enter(Phase::Idle, now);
    setState(error ? State::SensorError : !away ? State::Between : m_anyContact ? State::NoReading : State::OffWrist, now);
}

void Engine::update(int64_t now)
{
    const Want w = want(now);
    const bool steps = m_recording && m_settings.mode == Mode::Active && !m_every10;
    if (steps != m_steps) {
        m_steps = steps;
        m_host.steps(steps);
    }

    switch (w) {
    case Want::Nothing:
        if (m_phase != Phase::Idle)
            enter(Phase::Idle, now);
        m_away = false;
        m_due = m_retry = 0;
        m_failures = 0;
        setState(m_why, now);
        break;

    case Want::Stream:
        if (m_phase == Phase::Streaming) {
            enter(Phase::Streaming, m_since); // the display may matter now
        } else if (looked() || now >= m_retry) {
            enter(Phase::Streaming, now);
            m_retry = 0;
        } else {
            break;
        }
        if (!m_recording)
            setState(m_why, now);
        else if (m_state != State::OffWrist && m_state != State::NoReading && m_state != State::SensorError)
            setState(State::Measuring, now);
        break;

    case Want::Readings:
        m_retry = 0;
        if (m_phase == Phase::Streaming) {
            // Nobody looks any more, or the active time is over
            m_due = now + interval();
            const bool away = m_anySample && !m_anyRate && !m_anyContact;
            enter(Phase::Idle, now);
            setState(away ? State::OffWrist : State::Between, now);
        }
        if (m_phase == Phase::Idle) {
            if (now >= m_due) {
                enter(Phase::Settling, now);
                setState(State::Between, now);
            } else if (m_state != State::OffWrist && m_state != State::NoReading && m_state != State::SensorError) {
                setState(State::Between, now);
            }
        }
        if (m_phase == Phase::Settling
            && (now - m_since >= kSettle || (m_stillSince && now - m_stillSince >= kStill))) {
            enter(Phase::Reading, now);
            setState(State::Measuring, now);
        }
        if (m_phase == Phase::Reading && (now - m_since >= kReading || m_goodInRow >= kGood))
            finishReading(now);
        break;
    }
    arm(now);
}

void Engine::arm(int64_t now)
{
    int64_t at = 0;
    bool awake = false;
    switch (m_phase) {
    case Phase::Settling:
        at = m_since + kSettle;
        awake = true;
        break;
    case Phase::Reading:
        at = m_since + kReading;
        awake = true;
        break;
    case Phase::Streaming:
        break;
    case Phase::Idle:
        // recording and idle: a reading, or the next try of a stream
        if (m_recording)
            at = m_retry ? m_retry : m_due;
        break;
    }
    // The end of a night without readings
    if (m_why == State::Night && !m_recording && m_phase == Phase::Idle) {
        const int m = m_host.minute();
        if (m >= 0)
            at = now + ((m_settings.nightTo - m + 1440 - 1) % 1440 + 1) * 60000LL;
    }
    // The end of the active time
    if (m_phase == Phase::Streaming && m_recording && m_settings.mode == Mode::Active && !m_every10 && !m_ride
        && !m_display)
        at = m_activeUntil;
    if (at == m_alarm && awake == m_awake)
        return;
    // The end of the night moves with the rounding to minutes: not for that
    if (m_why == State::Night && !awake && !m_awake && m_alarm > now && at && std::llabs(at - m_alarm) < 120000)
        return;
    m_alarm = at;
    m_awake = awake;
    m_host.alarm(at, awake);
}

void Engine::setSettings(const Settings &settings, int64_t now)
{
    if (settings.mode != m_settings.mode) {
        m_due = m_retry = 0;
        m_away = false;
        if (m_phase != Phase::Streaming)
            enter(Phase::Idle, now);
    }
    m_settings = settings;
    update(now);
}

void Engine::setDisplay(bool on, int64_t now)
{
    if (on == m_display)
        return;
    m_display = on;
    if (!on) {
        if (m_settings.mode == Mode::Active)
            m_activeUntil = now + kActive;
    } else if (m_away && now - m_glance >= kGlance) {
        // Somebody may have put it on
        m_glance = now;
        m_due = m_retry = now;
    }
    update(now);
}

void Engine::setCharging(bool charging, int64_t now)
{
    if (charging == m_charging)
        return;
    m_charging = charging;
    if (!charging)
        m_due = m_retry = now;
    update(now);
}

void Engine::setRide(bool ride, int64_t now)
{
    if (ride == m_ride)
        return;
    m_ride = ride;
    if (ride)
        m_retry = now;
    update(now);
}

void Engine::setWatched(bool watched, int64_t now)
{
    if (watched == m_watched)
        return;
    m_watched = watched;
    update(now);
}

void Engine::sample(const Sample &s, int64_t now)
{
    if (!m_sensor || s.t < m_started - 1000 || s.t > now + kAhead) // the hub kept it from an earlier time
        return;
    if (m_recording)
        m_host.store(s);

    m_anySample = true;
    m_failures = 0;
    m_anyContact |= s.quality != NoContact;
    if (s.bpm > 0 && s.quality != NoContact) {
        m_nothing = 0;
        m_contact = false;
        m_anyRate = true;
        m_away = false;
    } else {
        if (!m_nothing)
            m_nothing = std::max<int64_t>(s.t, 1);
        m_contact |= s.quality != NoContact;
    }
    m_goodInRow = s.good() ? m_goodInRow + 1 : 0;

    if (m_phase == Phase::Streaming && m_recording) {
        if (m_nothing && s.t - m_nothing >= kAway) {
            setState(m_contact ? State::NoReading : State::OffWrist, now);
            if (!looked() && want(now) == Want::Stream) {
                m_away = true;
                m_retry = now + kRetry;
                enter(Phase::Idle, now);
            }
        } else if (!m_nothing || m_state == State::SensorError) {
            setState(State::Measuring, now);
        }
    }
    update(now);
}

void Engine::acceleration(double g, int64_t now)
{
    if (m_phase != Phase::Settling)
        return;
    // Gravity changes its direction with the wrist: the change counts, not the value
    if (!m_stillSince || std::fabs(g - m_lastG) > kStillG)
        m_stillSince = now;
    m_lastG = g;
    update(now);
}

void Engine::step(int64_t now)
{
    if (!m_steps)
        return;
    m_activeUntil = now + kActive;
    update(now);
}

void Engine::silent(int64_t now)
{
    if (m_phase != Phase::Streaming)
        return;
    m_failures++;
    if (m_recording)
        setState(State::SensorError, now);
    if (looked() || m_ride) {
        // Again at once: somebody waits for it
        enter(Phase::Idle, now);
        enter(Phase::Streaming, now);
    } else {
        m_retry = now + std::min<int64_t>(kRetry, kSilence << std::min(m_failures, 5));
        enter(Phase::Idle, now);
    }
    update(now);
}

void Engine::restarted(int64_t)
{
    if (m_sensor)
        m_host.sensor(true, m_dark);
    if (m_accel)
        m_host.accelerometer(true);
    if (m_steps)
        m_host.steps(true);
}

void Engine::tick(int64_t now)
{
    update(now);
}

} // namespace heart
