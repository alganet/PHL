--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_intersect() renders a non-string value on every comparison of php's sort and merge, and the callback members sort a lone array and every array before a refused one
--FILE--
<?php
/* array_intersect() is php's sort-and-merge: every operand is sorted by
 * string order and the lists are walked in step, and a value that is not a
 * string is rendered on EVERY comparison -- so the warnings and __toString()
 * calls it makes are the comparison count. The callback members share the
 * walk: a lone array is still sorted and walked, and an operand that is not
 * an array is refused only once the ones before it are sorted. */
$aiqLog = [];
set_error_handler(function ($n, $s) use (&$aiqLog) { $aiqLog[] = 'warn'; return true; });
class AiqT { function __construct(public $v) {} function __toString(): string { global $aiqLog; $aiqLog[] = "str($this->v)"; return (string)$this->v; } }
$aiqCb = function ($a, $b) use (&$aiqLog) { $aiqLog[] = "cb($a,$b)"; return $a <=> $b; };
function aiqShow($label, $fn) {
    global $aiqLog;
    $aiqLog = [];
    try { $r = json_encode($fn()); } catch (Throwable $e) { $r = get_class($e) . ': ' . $e->getMessage(); }
    echo $label, ' => ', $r, "\n  ", implode(' ', $aiqLog), "\n";
}
aiqShow('arrays', fn() => array_intersect([[1], 'a', 2], ['a', [2]]));
aiqShow('keys kept', fn() => array_intersect(['x' => [1], 'a', 'y' => 2], [0 => 'a', 'x' => [1], 3 => [2]]));
aiqShow('objects', fn() => array_intersect([new AiqT(2), new AiqT(1), 'z'], ['1', new AiqT(2)]));
aiqShow('three', fn() => array_intersect([3, 1, 2, 1], ['1', '2'], [2, 1, 9]));
aiqShow('lone', fn() => array_intersect([[1], [2], 'a']));
aiqShow('uintersect lone', fn() => array_uintersect([3, 1, 2], $aiqCb));
aiqShow('udiff lone', fn() => array_udiff([3, 1, 2], $aiqCb));
aiqShow('diff_ukey lone', fn() => array_diff_ukey([3, 1, 2], $aiqCb));
aiqShow('udiff_assoc lone', fn() => array_udiff_assoc([3, 1, 2], $aiqCb));
aiqShow('late non-array', fn() => array_intersect([[1], [2]], 5));
aiqShow('late non-array, callback', fn() => array_udiff([2, 1], [3], 'x', $aiqCb));
restore_error_handler();
?>
--EXPECT--
arrays => [[1],"a"]
  warn warn warn warn warn warn warn warn warn
keys kept => {"x":[1],"0":"a"}
  warn warn warn warn warn warn warn warn warn warn warn warn
objects => [{"v":2},{"v":1}]
  str(2) str(1) str(1) str(2) str(2) str(1) str(1) str(2) str(2) str(2) str(2)
three => {"1":1,"2":2,"3":1}
  
lone => [[1],[2],"a"]
  warn warn warn warn warn warn
uintersect lone => [3,1,2]
  cb(3,1) cb(2,1) cb(3,2) cb(1,2) cb(2,3)
udiff lone => [3,1,2]
  cb(3,1) cb(2,1) cb(3,2) cb(1,2) cb(2,3)
diff_ukey lone => [3,1,2]
  cb(0,1) cb(1,2)
udiff_assoc lone => [3,1,2]
  
late non-array => TypeError: array_intersect(): Argument #2 must be of type array, int given
  warn warn
late non-array, callback => TypeError: array_udiff(): Argument #3 must be of type array, string given
  cb(2,1)
