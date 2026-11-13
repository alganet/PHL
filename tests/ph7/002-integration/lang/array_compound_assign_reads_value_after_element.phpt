--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`$a[$k] .= $v` reads a plain-variable value after the element, as php does
--DESCRIPTION--
php's compound assignment to an array element reads a plain-variable value
last: the key's `Undefined variable`, its null-offset deprecation and the
element's `Undefined array key` come first, a string offset's refusal leaves
it unread, and `$a[$s = 'z'] .= $s` appends the new $s. Here the value was
loaded before everything else.
--FILE--
<?php
set_error_handler(function($n,$m){echo "[$m] "; return true;});
function b(){ $s = "abc"; try { $s[$c] .= $b; } catch (Error $e) { echo $e->getMessage(); } echo "\n"; }
function c(){ $a = []; $a[$c][$d] .= $b; echo "\n"; }
function d(){ $a = []; $a[] .= $b; echo "\n"; }
function e(){ $x .= $b; echo "\n"; }
function t5() { $a = []; $a[$c] .= $b; echo "\n"; }
function t6() { $a = ['' => 1]; $a[$c] += $b; echo "\n"; }
b();c();d();e();t5();t6(); restore_error_handler();
$a = ['z' => 'q']; $s = 'old'; $a[$s = 'z'] .= $s; var_dump($a);
$n = [5]; $v = 3; foreach (['+=', '-=', '*=', '/=', '%=', '**=', '&=', '|=', '^=', '<<=', '>>=', '.='] as $op) { $m = [10]; $w = 3; eval("\$m[0] $op \$w;"); echo "$op ", var_export($m[0], true), "\n"; }
$n[0] += $n[0]; var_dump($n);
$b = [1]; $b[0] .= $b[0]; var_dump($b);
$s2 = 'abc'; $u = 'x'; try { $s2[0] .= $u; } catch (Error $e) { echo $e->getMessage(), "\n"; }
set_error_handler(function($n, $m) { throw new Exception($m); });
try { $t = ['k' => 1]; $t['k'] += $undef; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; } var_dump($t);
try { $t = []; $t['k'] .= 'x'; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; } var_dump($t);
restore_error_handler();
$r = 1; $ref = &$r; $c = [1]; $c[0] += $ref; var_dump($c);
$g = [1]; function h() { global $g; $x = 2; $g[0] += $x; } h(); var_dump($g);

--EXPECT--
[Undefined variable $c] [String offset cast occurred] Cannot use assign-op operators with string offsets
[Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] [Undefined array key ""] [Undefined variable $d] [Using null as an array offset is deprecated, use an empty string instead] [Undefined array key ""] [Undefined variable $b] 
[Undefined variable $b] 
[Undefined variable $b] [Undefined variable $x] 
[Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] [Undefined array key ""] [Undefined variable $b] 
[Undefined variable $c] [Using null as an array offset is deprecated, use an empty string instead] [Undefined variable $b] 
array(1) {
  ["z"]=>
  string(2) "qz"
}
+= 13
-= 7
*= 30
/= 3.3333333333333335
%= 1
**= 1000
&= 2
|= 11
^= 9
<<= 80
>>= 1
.= '103'
array(1) {
  [0]=>
  int(10)
}
array(1) {
  [0]=>
  string(2) "11"
}
Cannot use assign-op operators with string offsets
caught: Undefined variable $undef
array(1) {
  ["k"]=>
  int(1)
}
caught: Undefined array key "k"
array(0) {
}
array(1) {
  [0]=>
  int(2)
}
array(1) {
  [0]=>
  int(3)
}
