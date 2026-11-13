--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`$a[$k] = $v` reads a plain-variable value after the subscript, as php does
--DESCRIPTION--
php's array store reads a plain-variable VALUE inside the store itself, after
the subscript: the key's `Undefined variable` and the null-offset deprecation
come first, an error handler that throws on either leaves the value unread
and nothing written, and `$a[$b = 5] = $b` stores 5. Here the value was loaded
before the key, so its warning came first and the store read the old $b.
A value that is the store's own base variable (`$b[0][0] = $b`) is read
first, before the container is fetched for writing, in both.
--FILE--
<?php
set_error_handler(function($n, $m) { echo "[$m] "; return true; });
function t1() { $a[$c] = $b; echo "\n"; }
function t2() { $a[$c][$d] = $b; echo "\n"; }
function t3() { $a = []; $a[$c] = $b . $e; echo "\n"; }
function t4() { $o = new stdClass; $o->{$c} = $b; echo "\n"; }
function t7() { $a = []; $a[$c ?? 'x'] = $b; echo "\n"; }
function t9() { $a = []; $a[$c] = $b = $d; echo "\n"; }
t1(); t2(); t3(); t4(); t7(); t9(); restore_error_handler();
$a = []; $b = 1; $a[$b = 5] = $b; var_dump($a);
$x = [1, 2]; $a = []; $a['k'] = $x; $x[] = 3; var_dump($a, $x);
$r = 1; $ref = &$r; $a = []; $a[0] = $ref; $r = 2; var_dump($a);
class AA implements ArrayAccess { function offsetExists($o): bool { return true; } function offsetGet($o): mixed { return 1; } function offsetSet($o, $v): void { echo "set ", var_export($o, true), "=", var_export($v, true), "\n"; } function offsetUnset($o): void {} }
$o = new AA; $v = 'val'; $o['k'] = $v; $o[] = $v; $o[null] = $v;
$s = 'abc'; $c = 'Z'; $s[1] = $c; var_dump($s);
$n = [[1]]; $q = 9; $n[0][1] = $q; var_dump($n);
$z = $w[0] = $b; var_dump($z, $w);
function g() { global $gg; $gg = []; $val = 3; $gg['x'] = $val; static $st = []; $st['y'] = $val; return [$gg, $st]; }
var_dump(g());
set_error_handler(function($n, $m) { throw new Exception($m); });
try { $t = []; $t["k"] = $undef; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; }
try { $t = []; $t[$undefk] = 1; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; var_dump($t); }
try { $t = []; $kk = null; $t[$kk] = $undef2; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; var_dump($t); }
restore_error_handler();
$arr = [1]; $arr[0] = $arr; var_dump($arr);
$self = ['a']; $self[] = $self; var_dump(count($self));
for ($i = 0; $i < 3; $i++) { $acc[$i] = $i; } var_dump($acc);
$this_ = 1;
function selfstores() { $q = [[]]; $q[0][0] = $q; var_dump($q); $s = []; $s[0] = $s; var_dump($s); $r[0] ??= 7; var_dump($r); }
selfstores();

--EXPECT--
[Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] [Undefined variable $b] 
[Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] [Undefined variable $d] [Using null as an array offset is deprecated, use an empty string instead] [Undefined variable $b] 
[Undefined variable $b] [Undefined variable $e] [Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] 
[Undefined variable $b] [Undefined variable $c] 
[Undefined variable $b] 
[Undefined variable $d] [Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] 
array(1) {
  [5]=>
  int(5)
}
array(1) {
  ["k"]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(2)
  }
}
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
}
array(1) {
  [0]=>
  int(1)
}
set 'k'='val'
set NULL='val'
set NULL='val'
string(3) "aZc"
array(1) {
  [0]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(9)
  }
}
int(5)
array(1) {
  [0]=>
  int(5)
}
array(2) {
  [0]=>
  array(1) {
    ["x"]=>
    int(3)
  }
  [1]=>
  array(1) {
    ["y"]=>
    int(3)
  }
}
caught: Undefined variable $undef
caught: Undefined variable $undefk
array(0) {
}
caught: Using null as an array offset is deprecated, use an empty string instead
array(0) {
}
array(1) {
  [0]=>
  array(1) {
    [0]=>
    int(1)
  }
}
int(2)
array(3) {
  [0]=>
  int(0)
  [1]=>
  int(1)
  [2]=>
  int(2)
}
array(1) {
  [0]=>
  array(1) {
    [0]=>
    array(1) {
      [0]=>
      array(0) {
      }
    }
  }
}
array(1) {
  [0]=>
  array(0) {
  }
}
array(1) {
  [0]=>
  int(7)
}
