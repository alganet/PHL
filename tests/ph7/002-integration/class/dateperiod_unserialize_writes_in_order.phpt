--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod unserialize writes each member in turn with no rollback
--FILE--
<?php
// DatePeriod::__unserialize() checks each member and writes it in turn, in
// php's order -- start, end, current, interval, recurrences, then the two
// flags -- with no rollback: a member it refuses leaves the ones before it
// written. A null date leaves the period's own as it was, and the dates are
// copies of the ones passed in.
$utc = new DateTimeZone('UTC');
$show = function (DatePeriod $p) {
    $f = fn($d) => $d ? $d->format('Y-m-d') : 'null';
    return sprintf("start %s end %s current %s interval %dd recurrences %d start? %s",
        $f($p->start), $f($p->end), $f($p->current), $p->interval->d, $p->recurrences,
        var_export($p->include_start_date, true));
};
$fresh = fn() => new DatePeriod(new DateTime('2022-07-14', $utc), new DateInterval('P1D'),
    new DateTime('2022-07-16', $utc));
$data = [
    'start' => new DateTime('2024-08-28', $utc), 'end' => new DateTime('2024-08-29', $utc),
    'current' => new DateTime('2024-08-27', $utc), 'interval' => new DateInterval('P2D'),
    'recurrences' => 2, 'include_start_date' => false, 'include_end_date' => true,
];
$bad = [
    'bad include_end_date' => ['include_end_date' => 'yes'],
    'bad include_start_date' => ['include_start_date' => 'yes'],
    'bad recurrences' => ['recurrences' => -1],
    'bad interval' => ['interval' => 'P1D'],
    'bad current' => ['current' => '2024-08-27'],
    'bad end' => ['end' => 5],
    'null dates' => ['start' => null, 'end' => null, 'current' => null],
];
foreach ($bad as $name => $over) {
    $p = $fresh();
    try {
        $p->__unserialize(array_merge($data, $over));
        echo "$name: accepted\n";
    } catch (Error $e) {
        echo "$name: ", $e->getMessage(), "\n";
    }
    echo "  ", $show($p), "\n";
}
$p = $fresh();
$p->__unserialize($data);
$data['start']->modify('+1 year');
echo "copied: ", $show($p), "\n";
--EXPECT--
bad include_end_date: Invalid serialization data for DatePeriod object
  start 2024-08-28 end 2024-08-29 current 2024-08-27 interval 2d recurrences 2 start? false
bad include_start_date: Invalid serialization data for DatePeriod object
  start 2024-08-28 end 2024-08-29 current 2024-08-27 interval 2d recurrences 2 start? true
bad recurrences: Invalid serialization data for DatePeriod object
  start 2024-08-28 end 2024-08-29 current 2024-08-27 interval 2d recurrences 1 start? true
bad interval: Invalid serialization data for DatePeriod object
  start 2024-08-28 end 2024-08-29 current 2024-08-27 interval 1d recurrences 1 start? true
bad current: Invalid serialization data for DatePeriod object
  start 2024-08-28 end 2024-08-29 current null interval 1d recurrences 1 start? true
bad end: Invalid serialization data for DatePeriod object
  start 2024-08-28 end 2022-07-16 current null interval 1d recurrences 1 start? true
null dates: accepted
  start 2022-07-14 end 2022-07-16 current null interval 2d recurrences 2 start? false
copied: start 2024-08-28 end 2024-08-29 current 2024-08-27 interval 2d recurrences 2 start? false
