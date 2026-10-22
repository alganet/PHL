--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$GLOBALS stays the global symbol table when the script compiles a nested array literal as a default: that compile frees the first two value slots, and $GLOBALS no longer lands in slot 0, where the engine assumed it was.
--FILE--
<?php
// Compiling a nested array literal -- here, as a parameter default and as a
// property default -- frees the slots it evaluated in before $GLOBALS is made.
function nested(array $a = [['x'], 'y']) { return $a; }
class WithNested { public array $list = [['y'], [1, [2]]]; }
var_dump(nested()[0][0], (new WithNested)->list[1][1][0]);

// $GLOBALS is still the global symbol table, whatever slot it landed in.
var_dump(isset($GLOBALS['_SERVER']), is_array($GLOBALS['_SERVER']), $GLOBALS['GLOBALS'] ?? 'absent');
$v = 5;
var_dump($GLOBALS['v']);
$GLOBALS['w'] = 7;
var_dump($w);
$s = &$_SERVER;
var_dump(is_array($s));
function sees() { return array_key_exists('v', $GLOBALS); }
var_dump(sees());
--EXPECT--
string(1) "x"
int(2)
bool(true)
bool(true)
string(6) "absent"
int(5)
int(7)
bool(true)
bool(true)
