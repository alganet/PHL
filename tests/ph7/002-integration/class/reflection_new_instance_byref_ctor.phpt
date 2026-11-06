--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
newInstance() hands a by-reference constructor parameter a copy, with php's warning
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Sink {
    public function __construct(&$slot, $plain = null) {
        $slot = 'written';
    }
}
$class = new ReflectionClass('Sink');

$x = 'original';
$class->newInstance($x);
var_dump($x);

$x = 'original';
$class->newInstanceArgs([$x]);
var_dump($x);

// an array element that IS a reference still binds
$x = 'original';
$args = [&$x];
$class->newInstanceArgs($args);
var_dump($x);

$x = 'original';
$class->newInstanceArgs(['slot' => $x]);
var_dump($x);
?>
--EXPECTF--

Warning: Sink::__construct(): Argument #1 ($slot) must be passed by reference, value given in %s on line 10
string(8) "original"

Warning: Sink::__construct(): Argument #1 ($slot) must be passed by reference, value given in %s on line 14
string(8) "original"
string(7) "written"

Warning: Sink::__construct(): Argument #1 ($slot) must be passed by reference, value given in %s on line 24
string(8) "original"
