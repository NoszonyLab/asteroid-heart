# How it works

## Readings

At its time the watch is woken, together with other wakes if there are any within a minute. The
accelerometer is looked at until the wrist is still for two seconds, for ten seconds at most. Then the
sensor runs until three good readings in a row, for 30 seconds at most. Nothing else keeps the watch awake.

Readings without contact, or without a heart rate, for a minute end the measuring: the sensor is off then,
and tried again every ten minutes, when the display comes on, or after charging.

During a ride there is a reading a second. While the live page is open, too; with measuring off they are
shown and not stored.

`heartd` is one of several clients of sensorfw, and no other has to stop for it.

## Data

`heart.db` is SQLite, with files only the user can read. A sample has four bytes: seconds from the start of
its chunk of five minutes (2), beats per minute (1, 0: none), quality (1: no contact, unreliable, low,
medium, high). What is read is written after a minute at the latest.

`span` tells for every second why there are readings or none. Times are of `CLOCK_BOOTTIME` and the boot
they were taken in; `clock` tells what time of the day that was. Setting the clock moves no reading, and
readings from before the clock was set get their time when it is.

A damaged file is kept as `heart.db.damaged-N`, until it is as old as the readings may get or all readings
are deleted.

## Values

Readings of unreliable quality are stored and not shown. *Lowest at rest* is the lowest mean of ten full
minutes or of three readings in a row, of good quality, on a day with readings in four hours.

## D-Bus

`org.asteroidos.Heart` on the session bus, answers are JSON:

| Method of `org.asteroidos.Heart1` | |
|---|---|
| `Latest` | the last reading; does not start the sensor |
| `Attach(live)`, `Detach` | the state now and, as `StateChanged`, later; with `live` the sensor runs |
| `Range(from, to, count)` | at most 1000 columns of a chart, and the gaps |
| `Day(date)` | the values of a day |
| `GetSettings`, `SetSettings` | |
| `Delete(from, to)`, `DeleteAll` | |

`StateChanged` is only sent to those who attached. Logs have states, never values.

## Measuring all the time

`always` stores a reading a second. It is in the list of the app only when it is built with
`-DOFFER_ALWAYS=ON`.
