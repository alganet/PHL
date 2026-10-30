--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset() of a variable named at run time drops that name, and the variable reads as undefined after it
--FILE--
<?php
$a = 1; $b = &$a; $n = 'a'; unset($$n); var_dump(isset($a), $b);
function f() { $x = 2; $k = 'x'; unset($$k); var_dump(isset($x)); $x = 3; var_dump($x); }
f();
try { $t = 4; $m = 't'; unset($$m); var_dump(isset($t)); } catch (Exception $e) {}
class D { function __destruct() { echo "destruct\n"; } }
$d = new D; $dn = 'd'; unset($$dn); echo "after destruct\n";
$arr = ['k' => 1, 'j' => 2]; $an = 'arr'; unset($$an['k']); var_dump($arr);
$p = 'q'; $q = 'r'; $r = 5; unset($$$p); var_dump(isset($r), isset($q));
$s = 5; unset(${'s'}); var_dump(isset($s));
$u = 1; $w = 2; $un = 'u'; $wn = 'w'; unset($$un, $$wn); var_dump(isset($u), isset($w));
$z = 1; $zn = 'z'; unset(${$zn}); var_dump(isset($z));
$nm = 5; $num = 'nm'; unset( $$num , ); var_dump(isset($nm));
$GLOBALS['gg'] = 1; function g() { $nn = 'gg'; global $gg; unset($$nn); var_dump(isset($gg), isset($GLOBALS['gg'])); } g();
$v = 5; $vn = 'v'; unset($$vn); var_dump(isset($v), $v ?? 'gone');
unset(${"x" . "y"});
echo "end\n";
?>
--EXPECT--
bool(false)
int(1)
bool(false)
int(3)
bool(false)
destruct
after destruct
array(1) {
  ["j"]=>
  int(2)
}
bool(false)
bool(true)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(true)
bool(false)
string(4) "gone"
end
