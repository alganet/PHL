--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateInterval constructor reads the full ISO interval grammar
--FILE--
<?php
// DateInterval's constructor reads its string with the same ISO-8601 scanner a
// DatePeriod string goes through: parts split by '/', a space, a '.', a ',' or
// a tab, in any order. A duration is the interval (several fold into one, and a
// recurrence count is ignored); with no duration, a start and an end date are
// the interval between them, `days` included; anything else is "Failed to parse
// interval".
date_default_timezone_set('Europe/Oslo');
foreach ([
    'P1D', 'P1D ', ' P1D', '/P1D', 'P1D,P2D', 'P1D.', "P1D\t", 'R5/P1D', 'P1D/R5', 'R0/P1D',
    '2008-05-11T15:30:00Z/2007-03-01T13:00:00Z',
    '2007-05-11T15:30:00Z/2008-03-01T13:00:00Z',
    '2007-05-11T15:30:00Z 2008-03-01T13:00:00Z',
    '20070511T153000Z/20080301T130000Z',
    'R2/2007-05-11T15:30:00Z/2008-03-01T13:00:00Z',
    '2024-01-31T00:00:00Z/2024-03-01T00:00:00Z',
    '2007-05-11T15:30:00Z/2007-05-11T15:30:00Z',
    '2007-05-11T15:30:00Z/P1D', 'P1D/2007-05-11T15:30:00Z',
    '2007-05-11T15:30:00Z/', '2007-05-11T15:30:00Z', 'R5', ' ',
    '', 'P', 'P1.5D', '2007-05-11T15:30:00/2008-03-01T13:00:00', '2007-05-11T15:30:00Z/:00Z',
] as $spec) {
    try {
        $i = new DateInterval($spec);
        echo json_encode($spec), ': ', $i->format('%y %m %d %h:%i:%s %R days=%a'), "\n";
    } catch (Exception $e) {
        echo json_encode($spec), ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
--EXPECT--
"P1D": 0 0 1 0:0:0 + days=(unknown)
"P1D ": 0 0 1 0:0:0 + days=(unknown)
" P1D": 0 0 1 0:0:0 + days=(unknown)
"\/P1D": 0 0 1 0:0:0 + days=(unknown)
"P1D,P2D": 0 0 3 0:0:0 + days=(unknown)
"P1D.": 0 0 1 0:0:0 + days=(unknown)
"P1D\t": 0 0 1 0:0:0 + days=(unknown)
"R5\/P1D": 0 0 1 0:0:0 + days=(unknown)
"P1D\/R5": 0 0 1 0:0:0 + days=(unknown)
"R0\/P1D": 0 0 1 0:0:0 + days=(unknown)
"2008-05-11T15:30:00Z\/2007-03-01T13:00:00Z": 1 2 10 2:30:0 - days=437
"2007-05-11T15:30:00Z\/2008-03-01T13:00:00Z": 0 9 18 21:30:0 + days=294
"2007-05-11T15:30:00Z 2008-03-01T13:00:00Z": 0 9 18 21:30:0 + days=294
"20070511T153000Z\/20080301T130000Z": 0 9 18 21:30:0 + days=294
"R2\/2007-05-11T15:30:00Z\/2008-03-01T13:00:00Z": 0 9 18 21:30:0 + days=294
"2024-01-31T00:00:00Z\/2024-03-01T00:00:00Z": 0 0 30 0:0:0 + days=30
"2007-05-11T15:30:00Z\/2007-05-11T15:30:00Z": 0 0 0 0:0:0 + days=0
"2007-05-11T15:30:00Z\/P1D": 0 0 1 0:0:0 + days=(unknown)
"P1D\/2007-05-11T15:30:00Z": 0 0 1 0:0:0 + days=(unknown)
"2007-05-11T15:30:00Z\/": DateMalformedIntervalStringException: Failed to parse interval (2007-05-11T15:30:00Z/)
"2007-05-11T15:30:00Z": DateMalformedIntervalStringException: Failed to parse interval (2007-05-11T15:30:00Z)
"R5": DateMalformedIntervalStringException: Failed to parse interval (R5)
" ": DateMalformedIntervalStringException: Failed to parse interval ( )
"": DateMalformedIntervalStringException: Unknown or bad format ()
"P": DateMalformedIntervalStringException: Unknown or bad format (P)
"P1.5D": DateMalformedIntervalStringException: Unknown or bad format (P1.5D)
"2007-05-11T15:30:00\/2008-03-01T13:00:00": DateMalformedIntervalStringException: Unknown or bad format (2007-05-11T15:30:00/2008-03-01T13:00:00)
"2007-05-11T15:30:00Z\/:00Z": DateMalformedIntervalStringException: Unknown or bad format (2007-05-11T15:30:00Z/:00Z)
