--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateInterval takes the combined ISO form PYYYY-MM-DDTHH:MM:SS
--FILE--
<?php
/* php's duration grammar has a second, fixed-width shape beside P1Y2M...:
 * each field in its own range, anything else "Unknown or bad format". */
foreach (["P0001-00-00T00:00:00", "P0001-02-03T04:05:06", "P2012-13-01T00:00:00", "P0000-12-31T24:59:59", "P0000-00-32T00:00:00", "P0000-00-00T25:00:00", "P0000-00-00T00:60:00", "P1-02-03T04:05:06", "P0001-02-03"] as $s) { try { $i = new DateInterval($s); echo $s, ": ", $i->format("%y %m %d %h %i %s"), "\n"; } catch (Throwable $e) { echo $s, ": ", get_class($e), ": ", $e->getMessage(), "\n"; } }
$p = DatePeriod::createFromISO8601String("R2/2012-07-01T00:00:00Z/P0001-00-00T00:00:00"); foreach ($p as $d) echo $d->format("Y-m-d"), " "; echo "\n";
--EXPECT--
P0001-00-00T00:00:00: 1 0 0 0 0 0
P0001-02-03T04:05:06: 1 2 3 4 5 6
P2012-13-01T00:00:00: DateMalformedIntervalStringException: Unknown or bad format (P2012-13-01T00:00:00)
P0000-12-31T24:59:59: 0 12 31 24 59 59
P0000-00-32T00:00:00: DateMalformedIntervalStringException: Unknown or bad format (P0000-00-32T00:00:00)
P0000-00-00T25:00:00: DateMalformedIntervalStringException: Unknown or bad format (P0000-00-00T25:00:00)
P0000-00-00T00:60:00: DateMalformedIntervalStringException: Unknown or bad format (P0000-00-00T00:60:00)
P1-02-03T04:05:06: DateMalformedIntervalStringException: Unknown or bad format (P1-02-03T04:05:06)
P0001-02-03: DateMalformedIntervalStringException: Unknown or bad format (P0001-02-03)
2012-07-01 2013-07-01 2014-07-01 
