--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An argument TypeError's trace lists every argument the call passed
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function two(int $a, $b) {}
function third($a, $b, int $c) {}
function extra(int $a) {}
class C { function m(int $a) {} }

$calls = [
    fn() => two("x", 2),
    fn() => third([1], new stdClass, "z"),
    fn() => extra("x", 9, 10),
    fn() => (new C)->m("q"),
];
foreach ($calls as $call) {
    try {
        $call();
    } catch (TypeError $e) {
        $frame = $e->getTrace()[0];
        echo $frame['function'], ': ', json_encode(array_map(fn($v) => is_object($v) ? get_class($v) : $v, $frame['args'])), "\n";
    }
}
?>
--EXPECT--
two: ["x",2]
third: [[1],"stdClass","z"]
extra: ["x",9,10]
m: ["q"]
