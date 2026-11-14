--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateTime::diff() between two zones subtracts each date's own wall clock
--FILE--
<?php
// Two dates php does not call one zone are subtracted field by field, each
// on its own clock, the offset change taken off the seconds; the month a day
// borrow walks is the later date's (the earlier one's when inverted).
date_default_timezone_set('UTC');
$late = ['2024-02-29 23:59:59', '2024-03-01 00:00:00'];
$early = ['2024-01-31', '2023-03-12 02:30:00', '1999-12-31', '2023-11-05 01:30:00', '2024-02-29 12:00'];
$pairs = [['UTC', '+05:30'], ['America/New_York', 'Europe/Berlin'], ['EST', 'EDT'], ['-03:00', 'Asia/Kolkata'], ['+00:00', 'Z'], ['UTC', 'utc']];
foreach ($late as $a) {
    foreach ($early as $b) {
        foreach ($pairs as [$za, $zb]) {
            $x = new DateTime($a, new DateTimeZone($za));
            $y = new DateTime($b, new DateTimeZone($zb));
            printf("%s %s | %s %s | %s | %s\n", $a, $za, $b, $zb,
                $x->diff($y)->format('%R %yy %mm %dd %hh %im %ss %a'),
                $y->diff($x)->format('%R %yy %mm %dd %hh %im %ss %a'));
        }
    }
}
// across zones the day count is the instants' whole-day distance
$x = new DateTime('2024-03-30 00:00:00.700000', new DateTimeZone('+01:00'));
$y = new DateTime('2024-03-31 00:00:00.200000', new DateTimeZone('+01:00'));
$z = new DateTime('2024-03-30 23:00:00.200000', new DateTimeZone('UTC'));
echo $x->diff($y)->format('%a %h %i %s %f'), ' ', $x->diff($z)->format('%a %h %i %s %f'), "\n";
?>
--EXPECT--
2024-02-29 23:59:59 UTC | 2024-01-31 +05:30 | - 0y 0m 30d 5h 29m 59s 30 | + 0y 0m 30d 5h 29m 59s 30
2024-02-29 23:59:59 America/New_York | 2024-01-31 Europe/Berlin | - 0y 0m 30d 5h 59m 59s 30 | + 0y 0m 30d 5h 59m 59s 30
2024-02-29 23:59:59 EST | 2024-01-31 EDT | - 0y 0m 30d 0h 59m 59s 30 | + 0y 0m 30d 0h 59m 59s 30
2024-02-29 23:59:59 -03:00 | 2024-01-31 Asia/Kolkata | - 0y 0m 30d 8h 29m 59s 30 | + 0y 0m 30d 8h 29m 59s 30
2024-02-29 23:59:59 +00:00 | 2024-01-31 Z | - 0y 0m 29d 23h 59m 59s 29 | + 0y 0m 29d 23h 59m 59s 29
2024-02-29 23:59:59 UTC | 2024-01-31 utc | - 0y 0m 29d 23h 59m 59s 29 | + 0y 0m 29d 23h 59m 59s 29
2024-02-29 23:59:59 UTC | 2023-03-12 02:30:00 +05:30 | - 0y 11m 18d 2h 59m 59s 355 | + 0y 11m 18d 2h 59m 59s 355
2024-02-29 23:59:59 America/New_York | 2023-03-12 02:30:00 Europe/Berlin | - 0y 11m 18d 3h 29m 59s 355 | + 0y 11m 18d 3h 29m 59s 355
2024-02-29 23:59:59 EST | 2023-03-12 02:30:00 EDT | - 0y 11m 17d 22h 29m 59s 354 | + 0y 11m 17d 22h 29m 59s 354
2024-02-29 23:59:59 -03:00 | 2023-03-12 02:30:00 Asia/Kolkata | - 0y 11m 18d 5h 59m 59s 355 | + 0y 11m 18d 5h 59m 59s 355
2024-02-29 23:59:59 +00:00 | 2023-03-12 02:30:00 Z | - 0y 11m 17d 21h 29m 59s 354 | + 0y 11m 17d 21h 29m 59s 354
2024-02-29 23:59:59 UTC | 2023-03-12 02:30:00 utc | - 0y 11m 17d 21h 29m 59s 354 | + 0y 11m 17d 21h 29m 59s 354
2024-02-29 23:59:59 UTC | 1999-12-31 +05:30 | - 24y 1m 30d 5h 29m 59s 8827 | + 24y 1m 30d 5h 29m 59s 8827
2024-02-29 23:59:59 America/New_York | 1999-12-31 Europe/Berlin | - 24y 1m 30d 5h 59m 59s 8827 | + 24y 1m 30d 5h 59m 59s 8827
2024-02-29 23:59:59 EST | 1999-12-31 EDT | - 24y 1m 30d 0h 59m 59s 8827 | + 24y 1m 30d 0h 59m 59s 8827
2024-02-29 23:59:59 -03:00 | 1999-12-31 Asia/Kolkata | - 24y 1m 30d 8h 29m 59s 8827 | + 24y 1m 30d 8h 29m 59s 8827
2024-02-29 23:59:59 +00:00 | 1999-12-31 Z | - 24y 1m 29d 23h 59m 59s 8826 | + 24y 1m 29d 23h 59m 59s 8826
2024-02-29 23:59:59 UTC | 1999-12-31 utc | - 24y 1m 29d 23h 59m 59s 8826 | + 24y 1m 29d 23h 59m 59s 8826
2024-02-29 23:59:59 UTC | 2023-11-05 01:30:00 +05:30 | - 0y 3m 25d 3h 59m 59s 117 | + 0y 3m 25d 3h 59m 59s 117
2024-02-29 23:59:59 America/New_York | 2023-11-05 01:30:00 Europe/Berlin | - 0y 3m 25d 4h 29m 59s 117 | + 0y 3m 25d 4h 29m 59s 117
2024-02-29 23:59:59 EST | 2023-11-05 01:30:00 EDT | - 0y 3m 24d 23h 29m 59s 116 | + 0y 3m 24d 23h 29m 59s 116
2024-02-29 23:59:59 -03:00 | 2023-11-05 01:30:00 Asia/Kolkata | - 0y 3m 25d 6h 59m 59s 117 | + 0y 3m 25d 6h 59m 59s 117
2024-02-29 23:59:59 +00:00 | 2023-11-05 01:30:00 Z | - 0y 3m 24d 22h 29m 59s 116 | + 0y 3m 24d 22h 29m 59s 116
2024-02-29 23:59:59 UTC | 2023-11-05 01:30:00 utc | - 0y 3m 24d 22h 29m 59s 116 | + 0y 3m 24d 22h 29m 59s 116
2024-02-29 23:59:59 UTC | 2024-02-29 12:00 +05:30 | - 0y 0m 0d 17h 29m 59s 0 | + 0y 0m 0d 17h 29m 59s 0
2024-02-29 23:59:59 America/New_York | 2024-02-29 12:00 Europe/Berlin | - 0y 0m 0d 17h 59m 59s 0 | + 0y 0m 0d 17h 59m 59s 0
2024-02-29 23:59:59 EST | 2024-02-29 12:00 EDT | - 0y 0m 0d 12h 59m 59s 0 | + 0y 0m 0d 12h 59m 59s 0
2024-02-29 23:59:59 -03:00 | 2024-02-29 12:00 Asia/Kolkata | - 0y 0m 0d 20h 29m 59s 0 | + 0y 0m 0d 20h 29m 59s 0
2024-02-29 23:59:59 +00:00 | 2024-02-29 12:00 Z | - 0y 0m 0d 11h 59m 59s 0 | + 0y 0m 0d 11h 59m 59s 0
2024-02-29 23:59:59 UTC | 2024-02-29 12:00 utc | - 0y 0m 0d 11h 59m 59s 0 | + 0y 0m 0d 11h 59m 59s 0
2024-03-01 00:00:00 UTC | 2024-01-31 +05:30 | - 0y 1m 1d 5h 30m 0s 30 | + 0y 0m 30d 5h 30m 0s 30
2024-03-01 00:00:00 America/New_York | 2024-01-31 Europe/Berlin | - 0y 1m 1d 6h 0m 0s 30 | + 0y 0m 30d 6h 0m 0s 30
2024-03-01 00:00:00 EST | 2024-01-31 EDT | - 0y 1m 1d 1h 0m 0s 30 | + 0y 0m 30d 1h 0m 0s 30
2024-03-01 00:00:00 -03:00 | 2024-01-31 Asia/Kolkata | - 0y 1m 1d 8h 30m 0s 30 | + 0y 0m 30d 8h 30m 0s 30
2024-03-01 00:00:00 +00:00 | 2024-01-31 Z | - 0y 1m 1d 0h 0m 0s 30 | + 0y 0m 30d 0h 0m 0s 30
2024-03-01 00:00:00 UTC | 2024-01-31 utc | - 0y 1m 1d 0h 0m 0s 30 | + 0y 0m 30d 0h 0m 0s 30
2024-03-01 00:00:00 UTC | 2023-03-12 02:30:00 +05:30 | - 0y 11m 20d 3h 0m 0s 355 | + 0y 11m 18d 3h 0m 0s 355
2024-03-01 00:00:00 America/New_York | 2023-03-12 02:30:00 Europe/Berlin | - 0y 11m 20d 3h 30m 0s 355 | + 0y 11m 18d 3h 30m 0s 355
2024-03-01 00:00:00 EST | 2023-03-12 02:30:00 EDT | - 0y 11m 19d 22h 30m 0s 354 | + 0y 11m 17d 22h 30m 0s 354
2024-03-01 00:00:00 -03:00 | 2023-03-12 02:30:00 Asia/Kolkata | - 0y 11m 20d 6h 0m 0s 355 | + 0y 11m 18d 6h 0m 0s 355
2024-03-01 00:00:00 +00:00 | 2023-03-12 02:30:00 Z | - 0y 11m 19d 21h 30m 0s 354 | + 0y 11m 17d 21h 30m 0s 354
2024-03-01 00:00:00 UTC | 2023-03-12 02:30:00 utc | - 0y 11m 19d 21h 30m 0s 354 | + 0y 11m 17d 21h 30m 0s 354
2024-03-01 00:00:00 UTC | 1999-12-31 +05:30 | - 24y 2m 1d 5h 30m 0s 8827 | + 24y 1m 30d 5h 30m 0s 8827
2024-03-01 00:00:00 America/New_York | 1999-12-31 Europe/Berlin | - 24y 2m 1d 6h 0m 0s 8827 | + 24y 1m 30d 6h 0m 0s 8827
2024-03-01 00:00:00 EST | 1999-12-31 EDT | - 24y 2m 1d 1h 0m 0s 8827 | + 24y 1m 30d 1h 0m 0s 8827
2024-03-01 00:00:00 -03:00 | 1999-12-31 Asia/Kolkata | - 24y 2m 1d 8h 30m 0s 8827 | + 24y 1m 30d 8h 30m 0s 8827
2024-03-01 00:00:00 +00:00 | 1999-12-31 Z | - 24y 2m 1d 0h 0m 0s 8827 | + 24y 1m 30d 0h 0m 0s 8827
2024-03-01 00:00:00 UTC | 1999-12-31 utc | - 24y 2m 1d 0h 0m 0s 8827 | + 24y 1m 30d 0h 0m 0s 8827
2024-03-01 00:00:00 UTC | 2023-11-05 01:30:00 +05:30 | - 0y 3m 26d 4h 0m 0s 117 | + 0y 3m 25d 4h 0m 0s 117
2024-03-01 00:00:00 America/New_York | 2023-11-05 01:30:00 Europe/Berlin | - 0y 3m 26d 4h 30m 0s 117 | + 0y 3m 25d 4h 30m 0s 117
2024-03-01 00:00:00 EST | 2023-11-05 01:30:00 EDT | - 0y 3m 25d 23h 30m 0s 116 | + 0y 3m 24d 23h 30m 0s 116
2024-03-01 00:00:00 -03:00 | 2023-11-05 01:30:00 Asia/Kolkata | - 0y 3m 26d 7h 0m 0s 117 | + 0y 3m 25d 7h 0m 0s 117
2024-03-01 00:00:00 +00:00 | 2023-11-05 01:30:00 Z | - 0y 3m 25d 22h 30m 0s 116 | + 0y 3m 24d 22h 30m 0s 116
2024-03-01 00:00:00 UTC | 2023-11-05 01:30:00 utc | - 0y 3m 25d 22h 30m 0s 116 | + 0y 3m 24d 22h 30m 0s 116
2024-03-01 00:00:00 UTC | 2024-02-29 12:00 +05:30 | - 0y 0m 0d 17h 30m 0s 0 | + 0y 0m 0d 17h 30m 0s 0
2024-03-01 00:00:00 America/New_York | 2024-02-29 12:00 Europe/Berlin | - 0y 0m 0d 18h 0m 0s 0 | + 0y 0m 0d 18h 0m 0s 0
2024-03-01 00:00:00 EST | 2024-02-29 12:00 EDT | - 0y 0m 0d 13h 0m 0s 0 | + 0y 0m 0d 13h 0m 0s 0
2024-03-01 00:00:00 -03:00 | 2024-02-29 12:00 Asia/Kolkata | - 0y 0m 0d 20h 30m 0s 0 | + 0y 0m 0d 20h 30m 0s 0
2024-03-01 00:00:00 +00:00 | 2024-02-29 12:00 Z | - 0y 0m 0d 12h 0m 0s 0 | + 0y 0m 0d 12h 0m 0s 0
2024-03-01 00:00:00 UTC | 2024-02-29 12:00 utc | - 0y 0m 0d 12h 0m 0s 0 | + 0y 0m 0d 12h 0m 0s 0
0 23 59 59 500000 1 23 59 59 500000
