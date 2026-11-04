--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Restoring a DateInterval warns when f scales past an int
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// A DateInterval restored from a payload scales its `f` seconds to a
// microsecond count, and a product past what an int holds -- or a NAN or an
// infinity -- raises the float-to-int cast warning, from unserialize() and
// __set_state() alike.
$fields = 's:1:"y";i:0;s:1:"m";i:0;s:1:"d";i:0;s:1:"h";i:0;s:1:"i";i:0;s:1:"s";i:0;';
foreach (['i:9999999999990', 'd:1.5', 'd:-9.3E+12', 'd:NAN', 'd:INF', 's:3:"2.5"'] as $f) {
    $i = unserialize('O:12:"DateInterval":9:{' . $fields . 's:1:"f";' . $f . ';s:6:"invert";i:0;s:4:"days";b:0;}');
    echo "unserialize $f => ", var_export($i->f, true), "\n";
}
foreach ([9999999999990, 0.25, -INF] as $f) {
    $i = DateInterval::__set_state(['y' => 0, 'm' => 0, 'd' => 0, 'h' => 0, 'i' => 0, 's' => 0,
        'f' => $f, 'invert' => 0, 'days' => false]);
    echo "set_state ", var_export($f, true), " => ", var_export($i->f, true), "\n";
}
--EXPECTF--

Warning: The float 9.99999999999E+18 is not representable as an int, cast occurred in %s on line 8
unserialize i:9999999999990 => -8446744073719.552
unserialize d:1.5 => 1.5

Warning: The float -9.3E+18 is not representable as an int, cast occurred in %s on line 8
unserialize d:-9.3E+12 => 9146744073709.55

Warning: The float NAN is not representable as an int, cast occurred in %s on line 8
unserialize d:NAN => 0.0

Warning: The float INF is not representable as an int, cast occurred in %s on line 8
unserialize d:INF => 0.0
unserialize s:3:"2.5" => 2.5

Warning: The float 9.99999999999E+18 is not representable as an int, cast occurred in %s on line 12
set_state 9999999999990 => -8446744073719.552
set_state 0.25 => 0.25

Warning: The float -INF is not representable as an int, cast occurred in %s on line 12
set_state -INF => 0.0
