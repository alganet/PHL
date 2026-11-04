--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DatePeriod's recurrences property counts the included start and end dates
--FILE--
<?php
/* php stores the recurrence count plus one for an included start and one for
 * an included end (so a period bounded by an end date holds just those), and
 * getRecurrences() answers what is left, NULL when that is nothing. */
date_default_timezone_set('UTC');
$s = new DateTime('2018-12-31');
$i = new DateInterval('P1M');
foreach ([0, DatePeriod::EXCLUDE_START_DATE, DatePeriod::INCLUDE_END_DATE,
          DatePeriod::EXCLUDE_START_DATE | DatePeriod::INCLUDE_END_DATE] as $opt) {
    $p = new DatePeriod($s, $i, 5, $opt);
    echo $opt, ": ", json_encode([$p->getRecurrences(), $p->recurrences, iterator_count($p)]), "\n";
    $p = new DatePeriod($s, $i, new DateTime('2019-03-31'), $opt);
    echo $opt, " end: ", json_encode([$p->getRecurrences(), $p->recurrences, iterator_count($p)]), "\n";
}
$p = unserialize(serialize(new DatePeriod($s, $i, 5, DatePeriod::EXCLUDE_START_DATE)));
echo "unserialized: ", json_encode([$p->getRecurrences(), $p->recurrences, iterator_count($p)]), "\n";
--EXPECT--
0: [5,6,6]
0 end: [null,1,3]
1: [5,5,5]
1 end: [null,0,2]
2: [5,7,7]
2 end: [null,2,3]
3: [5,6,6]
3 end: [null,1,2]
unserialized: [5,5,5]
