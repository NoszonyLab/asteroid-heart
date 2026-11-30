# asteroid-heart

Heart rate over the day for [AsteroidOS](https://asteroidos.org) watches.

| Day | Readings | Zoom | Live |
|---|---|---|---|
| ![The heart rate of a day](docs/day.png) | ![A reading every ten minutes](docs/readings.png) | ![Four hours](docs/zoom.png) | ![Live](docs/live.png) |

- a reading every 10, 5 or 1 minutes, or only during rides of [asteroid-ride](https://github.com/NoszonyLab/asteroid-ride)
- the chart of a day, zoomed with the bezel or two taps, with lowest, average and highest
- where there are no readings, the reason
- no readings off the wrist and on the charger, others or none at night
- the data stay on the watch

It is no medical device.

## Requirements

- AsteroidOS with a heart rate sensor in sensorfw that sends every reading, as in
  [meta-fresh](https://github.com/NoszonyLab/meta-fresh).
- Qt 6.

## Install

Build the package as described below and install it on the watch:

```sh
opkg install asteroid-heart_*.ipk
```

## Use

Open **Pulse** and swipe between the day, the live value, the days and the settings. Two taps or the bezel
zoom the chart, a tap tells the value.

The readings are in `~/.local/share/asteroid-heart`. Removing the package leaves them there.

## How it works

`heartd` runs the sensor and stores the readings; the app only shows what it is told. Details are in
[`docs/HOW-IT-WORKS.md`](docs/HOW-IT-WORKS.md).

## Build

Add `layer/` to `bblayers.conf` of an AsteroidOS build and run:

```sh
bitbake asteroid-heart
```

The recipe builds the last commit on `main`. The package is in `tmp/deploy/ipk/`.

To run the tests on a computer with
[qml-asteroid](https://github.com/AsteroidOS/qml-asteroid):

```sh
cmake -S . -B build -DSTANDALONE=ON -DWITH_SENSORFW=OFF -DWITH_KEEPALIVE=OFF
cmake --build build && ctest --test-dir build
xvfb-run -s "-screen 0 450x450x24" tests/shots.py build shots
```

## License

GPL-3.0-or-later, see [`LICENSE.md`](LICENSE.md).
