// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "store.h"

namespace heart {

// A column of a chart
struct Bucket {
    int index = 0;
    uint8_t min = 0, max = 0;
    double avg = 0;
    int n = 0;
    bool joined = false; // measured without a pause since the bucket before
};

struct Summary {
    int min = 0, max = 0, avg = 0; // 0: nothing
    int resting = 0;
    int64_t worn = 0, measured = 0; // ms
    int n = 0;
};

// Only usable readings count. A pause is kPause without one.
std::vector<Bucket> buckets(const std::vector<Store::Point> &points, int64_t from, int64_t size, int count);
Summary summary(const std::vector<Store::Point> &points, const std::vector<Store::Span> &spans);

// The lowest mean of ten full minutes, or of three readings in a row with not more than 15 minutes
// between them; nothing without good readings in four hours of the day. Not a medical value.
int resting(const std::vector<Store::Point> &points);

constexpr int64_t kPause = 15000;

} // namespace heart
