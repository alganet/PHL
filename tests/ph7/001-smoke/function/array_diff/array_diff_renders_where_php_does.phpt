--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_diff() renders the other arrays' values, then the first's, and none where php has nothing to compare
--FILE--
<?php
/* array_diff() renders a value as a string exactly where php does, and the
 * rendering shows (an array element warns, a __toString() runs): every value
 * of the OTHER arrays first, then each of $array1's; with a single value in
 * $array1, the others only until one equals it; and nothing at all when
 * $array1 is empty, when it is alone, or when the others are empty. */
$adfLog = [];
set_error_handler(function ($n, $s) use (&$adfLog) { $adfLog[] = 'warn'; return true; });
class AdfT { function __construct(public $v) {} function __toString(): string { global $adfLog; $adfLog[] = "str($this->v)"; return (string)$this->v; } }
function adfShow($label, $fn) {
    global $adfLog;
    $adfLog = [];
    try { $r = json_encode($fn()); } catch (Throwable $e) { $r = get_class($e) . ': ' . $e->getMessage(); }
    echo $label, ' => ', $r, "\n  ", implode(' ', $adfLog), "\n";
}
adfShow('others first', fn() => array_diff([new AdfT('a1'), new AdfT('a2')], [new AdfT('b1')], [new AdfT('c1'), new AdfT('a2')]));
adfShow('one value stops at its match', fn() => array_diff([new AdfT('x')], [new AdfT('y'), new AdfT('x'), new AdfT('z')], [new AdfT('w')]));
adfShow('one value, no match', fn() => array_diff([[1]], ['a', [2]]));
adfShow('empty first', fn() => array_diff([], [[1], new AdfT('q')]));
adfShow('alone', fn() => array_diff([[1], [2], 'a']));
adfShow('others empty', fn() => array_diff([[1], new AdfT('e')], [], []));
adfShow('arrays', fn() => array_diff([[1], 'a', 2], ['a', [2]]));
adfShow('late non-array', fn() => array_diff([[1], [2]], [[3]], 5));
adfShow('one value, late non-array', fn() => array_diff([new AdfT('s')], [new AdfT('s')], 5));
restore_error_handler();
?>
--EXPECT--
others first => [{"v":"a1"}]
  str(b1) str(c1) str(a2) str(a1) str(a2)
one value stops at its match => []
  str(x) str(y) str(x)
one value, no match => []
  warn warn
empty first => []
  
alone => [[1],[2],"a"]
  
others empty => [[1],{"v":"e"}]
  
arrays => {"2":2}
  warn warn
late non-array => TypeError: array_diff(): Argument #3 must be of type array, int given
  
one value, late non-array => TypeError: array_diff(): Argument #3 must be of type array, int given
  str(s) str(s)
