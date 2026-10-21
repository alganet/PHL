--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An index expression inside a ?? operand is an ordinary read
--INI--
error_reporting=-1
--FILE--
<?php
// Only the base chain of a `??` operand is read silently: an expression inside
// the brackets (`$a[$b['x']]`) warns for what it misses, and ArrayAccess bases are
// asked offsetGet for their value at every link.
class AA implements ArrayAccess {
    public $d = ['x' => ['y' => 1], 'n' => null];
    function offsetExists($k): bool { echo "exists($k) "; return isset($this->d[$k]); }
    function offsetGet($k): mixed { echo "get($k) "; return $this->d[$k] ?? null; }
    function offsetSet($k, $v): void {} function offsetUnset($k): void {}
}
$a = new AA; $arr = ['x' => ['y' => 2]]; $u = [];
var_dump($a['x']['y'] ?? 'd1'); var_dump($a['missing']['y'] ?? 'd2'); var_dump($a['n'] ?? 'd3');
var_dump(isset($a['x']['y'])); var_dump(isset($a['missing']['y'])); var_dump(empty($a['x']['y']));
var_dump($arr['x']['y'] ?? 'd4', $arr['q']['r'] ?? 'd5', $u['a']['b']['c'] ?? 'd6');
$w = []; $w['a']['b'] ??= 5; var_dump($w);
function f() { return ['k' => 1]; } var_dump(f()['k'] ?? 'd7', f()['z'] ?? 'd8');
class S { public static $s = []; } var_dump(S::$s['k'] ?? 'd9');
$i = 'x'; var_dump($arr[$i]['y'] ?? 'd10', $arr[$u['nope'] ?? 'x']['y'] ?? 'd11');
var_dump($arr[$u['nope']] ?? 'd12');
--EXPECTF--
exists(x) get(x) int(1)
exists(missing) string(2) "d2"
exists(n) string(2) "d3"
exists(x) get(x) bool(true)
exists(missing) bool(false)
exists(x) get(x) bool(false)
int(2)
string(2) "d5"
string(2) "d6"
array(1) {
  ["a"]=>
  array(1) {
    ["b"]=>
    int(5)
  }
}
int(1)
string(2) "d8"
string(2) "d9"
int(2)
int(2)
PHP Warning:  Undefined array key "nope" in %s on line 19
PHP Deprecated:  Using null as an array offset is deprecated, use an empty string instead in %s on line 19
string(3) "d12"
