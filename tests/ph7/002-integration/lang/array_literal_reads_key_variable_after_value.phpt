--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`[$k => $v]` reads a plain-variable key after the value, as php does
--DESCRIPTION--
php compiles a plain variable used as an array-literal key into the element
insert itself, which reads it after the value ran: `[$c => $b]` warns for $b
first, then $c, and `[$k => $k = 'b']` keys the element 'b'. An undefined key
variable is the "" key with only its warning; php's null-offset deprecation is
for a defined null. Here the key was loaded before the value and an undefined
one went through the deprecation as a null.
--FILE--
<?php
set_error_handler(function($n, $m) { echo "[$m]\n"; return true; });
function f1() { echo "f1\n"; return 1; }
function undefined_pair() { var_dump([$c => $b]); }
function two_pairs() { var_dump([$c => $b, $d => $e]); }
function null_key() { $k = null; var_dump([1, $k => 2, 3]); }
function value_assigns_key() { $k = 'a'; var_dump([$k => $k = 'b']); }
function call_value() { $k = 'q'; var_dump([$k => f1(), $k => 2]); }
function byref_value() { $v = 1; $k = 'z'; $x = [$k => &$v]; $v = 2; var_dump($x); }
function bad_key() { $k = [1]; try { $x = [$k => f1()]; } catch (\Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
function destructure() { $arr = ['a' => 1, 'b' => 2]; $k = 'b'; ['a' => $p, $k => $q] = $arr; var_dump($p, $q); }
$gk = 'g';
var_dump([$gk => 1, $undef => 3]);
undefined_pair(); two_pairs(); null_key(); value_assigns_key(); call_value(); byref_value(); bad_key(); destructure();
set_error_handler(function($n, $m) { throw new Exception($m); });
function throw_undefined() { try { $x = [$u => f1()]; var_dump($x); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; } }
function throw_null() { $z = null; try { $x = [$z => f1()]; var_dump($x); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; } }
throw_undefined(); throw_null();
echo "done\n";
--EXPECT--
[Undefined variable $undef]
array(2) {
  ["g"]=>
  int(1)
  [""]=>
  int(3)
}
[Undefined variable $b]
[Undefined variable $c]
array(1) {
  [""]=>
  NULL
}
[Undefined variable $b]
[Undefined variable $c]
[Undefined variable $e]
[Undefined variable $d]
array(1) {
  [""]=>
  NULL
}
[Using null as an array offset is deprecated, use an empty string instead]
array(3) {
  [0]=>
  int(1)
  [""]=>
  int(2)
  [1]=>
  int(3)
}
array(1) {
  ["b"]=>
  string(1) "b"
}
f1
array(1) {
  ["q"]=>
  int(2)
}
array(1) {
  ["z"]=>
  &int(2)
}
f1
TypeError: Cannot access offset of type array on array
int(1)
int(2)
f1
caught Undefined variable $u
f1
caught Using null as an array offset is deprecated, use an empty string instead
done
