--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DatePeriod foreach error names no iterator method
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
// foreach over a DatePeriod is driven by its C iterator in php, so an error
// it raises -- an unconstructed period -- names no iterator method in its
// trace: the frame is the code running the loop. Calling the iterator's
// methods by hand still shows them.
class Lazy extends DatePeriod {
    public function __construct() {}
}
function walk($p) {
    foreach ($p as $d) {
        echo $d->format('Y-m-d'), "\n";
    }
}
try {
    walk(new Lazy());
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
    echo str_replace(__FILE__, 'FILE', $e->getTraceAsString()), "\n";
}
try {
    foreach (new Lazy() as $d) {}
} catch (Error $e) {
    echo str_replace(__FILE__, 'FILE', $e->getTraceAsString()), "\n";
}
$p = new DatePeriod(new DateTimeImmutable('2020-01-01', new DateTimeZone('UTC')), new DateInterval('P1D'), 1);
walk($p);
--EXPECT--
DateObjectError: Object of type DatePeriod has not been correctly initialized by calling parent::__construct() in its constructor
#0 FILE(15): walk(Object(Lazy))
#1 {main}
#0 {main}
2020-01-01
2020-01-02
