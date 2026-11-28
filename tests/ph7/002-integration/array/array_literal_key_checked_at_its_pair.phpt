--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal checks each explicit key as its pair is inserted, at the pair's line, before later pairs run
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=-1
--FILE--
<?php
/* php inserts an array literal pair by pair, so a key it refuses ends the
 * literal before the pairs after it run, and every key diagnostic names the
 * pair's own line -- the line its VALUE starts on. */
function f($x) { echo "f(", is_array($x) ? 'array' : $x, ")\n"; return $x; }
$k = [];
try {
    $c = [
        f(1) => 'x',
        $k => f('y'),
        f(3) => 'z',
    ];
} catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), ' @', $e->getLine(), "\n"; }
try {
    $c = [f(1) => 'x', f([]) => 2, f(3) => 3];
} catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), ' @', $e->getLine(), "\n"; }
$n = null;
$a = [
    'a' => f('A'),
    $n => f('B'),
    'c' => f('C'),
];
var_dump(array_keys($a));
$r = fopen('php://memory', 'r');
$a = [
    1 => 'x',
    $r => f('R'),
    f('after') => 3,
];
var_dump(count($a));
try {
    $o = new stdClass;
    $a = [
        'p' => 1,
        $o
            => 2,
    ];
} catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), ' @', $e->getLine(), "\n"; }
$v = 1;
try {
    $a = [
        'q' => 1,
        $k => &$v,
    ];
} catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), ' @', $e->getLine(), "\n"; }
--EXPECTF--
f(1)
f(y)
TypeError: Cannot access offset of type array on array @10
f(1)
f(array)
TypeError: Cannot access offset of type array on array @15
f(A)
f(B)

Deprecated: Using null as an array offset is deprecated, use an empty string instead in %s on line 20
f(C)
array(3) {
  [0]=>
  string(1) "a"
  [1]=>
  string(0) ""
  [2]=>
  string(1) "c"
}
f(R)

Warning: Resource ID#%d used as offset, casting to integer (%d) in %s on line 27
f(after)
int(3)
TypeError: Cannot access offset of type stdClass on array @36
TypeError: Cannot access offset of type array on array @43
