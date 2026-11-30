// SPDX-License-Identifier: GPL-3.0-or-later
#include "stats.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace heart {

namespace {
bool usable(const Store::Point &p)
{
    return Sample{ 0, p.bpm, p.quality }.usable();
}
}

std::vector<Bucket> buckets(const std::vector<Store::Point> &points, int64_t from, int64_t size, int count)
{
    std::vector<Bucket> out;
    if (size <= 0)
        return out;
    int64_t last = INT64_MIN / 2;
    double sum = 0;
    for (const Store::Point &p : points) {
        if (!usable(p) || p.utc < from)
            continue;
        const int64_t i = (p.utc - from) / size;
        if (i >= count)
            break;
        if (out.empty() || out.back().index != i) {
            Bucket b;
            b.index = int(i);
            b.min = b.max = p.bpm;
            b.joined = !out.empty() && p.utc - last <= kPause;
            out.push_back(b);
            sum = 0;
        }
        Bucket &b = out.back();
        b.min = std::min(b.min, p.bpm);
        b.max = std::max(b.max, p.bpm);
        sum += p.bpm;
        b.n++;
        b.avg = sum / b.n;
        last = p.utc;
    }
    return out;
}

int resting(const std::vector<Store::Point> &points)
{
    struct Minute {
        int64_t minute;
        double sum;
        int n;
        double mean() const { return sum / n; }
    };
    std::vector<Minute> minutes;
    std::set<int64_t> hours;
    for (const Store::Point &p : points) {
        if (!Sample{ 0, p.bpm, p.quality }.good())
            continue;
        const int64_t m = p.utc / 60000;
        hours.insert(m / 60);
        if (minutes.empty() || minutes.back().minute != m)
            minutes.push_back({ m, 0, 0 });
        minutes.back().sum += p.bpm;
        minutes.back().n++;
    }
    if (hours.size() < 4)
        return 0;

    double least = 0;
    auto take = [&least](double mean) {
        if (least == 0 || mean < least)
            least = mean;
    };
    // Ten minutes, of at least 40 readings each
    for (size_t i = 0, start = 0; i < minutes.size(); i++) {
        if (minutes[i].n < 40) {
            start = i + 1;
            continue;
        }
        if (i > start && minutes[i].minute != minutes[i - 1].minute + 1)
            start = i;
        if (i - start >= 9) {
            double sum = 0;
            for (size_t k = i - 9; k <= i; k++)
                sum += minutes[k].mean();
            take(sum / 10);
        }
    }
    // Readings: minutes that follow each other are one
    std::vector<Minute> readings;
    for (const Minute &m : minutes) {
        if (!readings.empty() && m.minute - readings.back().minute <= 1) {
            readings.back().minute = m.minute;
            readings.back().sum += m.sum;
            readings.back().n += m.n;
        } else {
            readings.push_back(m);
        }
    }
    for (size_t i = 2; i < readings.size(); i++)
        if (readings[i].minute - readings[i - 1].minute <= 15 && readings[i - 1].minute - readings[i - 2].minute <= 15)
            take((readings[i].mean() + readings[i - 1].mean() + readings[i - 2].mean()) / 3);
    return int(std::lround(least));
}

Summary summary(const std::vector<Store::Point> &points, const std::vector<Store::Span> &spans)
{
    Summary s;
    double sum = 0;
    for (const Store::Point &p : points) {
        if (!usable(p))
            continue;
        s.min = s.n ? std::min<int>(s.min, p.bpm) : p.bpm;
        s.max = std::max<int>(s.max, p.bpm);
        sum += p.bpm;
        s.n++;
    }
    if (s.n)
        s.avg = int(std::lround(sum / s.n));
    s.resting = resting(points);
    for (const Store::Span &p : spans) {
        if (p.state == State::Measuring || p.state == State::Between)
            s.worn += p.to - p.from;
        if (p.state == State::Measuring)
            s.measured += p.to - p.from;
    }
    return s;
}

} // namespace heart
