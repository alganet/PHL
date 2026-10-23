--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A string reached through a reference -- an object property bound with =&, the source of one, a typed one -- is REPLACED, so the other holder keeps its bytes and the property is a plain value again; an array reached through a reference is converted through it, for every holder to see
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$o = new stdClass; $x = "\xe9"; $o->p = &$x; $o->q = "\xe9";
mb_convert_variables('UTF-8', 'ISO-8859-1', $o);
var_dump($o); var_dump(bin2hex($x));
$x = "changed"; $o->p .= "!"; var_dump($o->p, $x);
// the property as the SOURCE of a reference
$o2 = new stdClass; $o2->p = "\xe9"; $r = &$o2->p;
mb_convert_variables('UTF-8', 'ISO-8859-1', $o2);
var_dump(bin2hex($o2->p), bin2hex($r)); $r = "R"; var_dump($o2->p);
// typed declared property bound by reference
class T { public string $s = ""; public ?array $a = null; }
$t = new T; $v = "\xe9"; $t->s = &$v; $arr = ["\xe9"]; $t->a = &$arr;
mb_convert_variables('UTF-8', 'ISO-8859-1', $t);
var_dump(bin2hex($t->s), bin2hex($v), bin2hex($t->a[0]), bin2hex($arr[0]));
try { $t->s = []; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
unset($o, $o2, $t); echo "done\n";
$inner = ["\xe9"]; $a = []; $a[0] = &$inner; $a[1] = "\xe9";
mb_convert_variables('UTF-8', 'ISO-8859-1', $a);
var_dump(bin2hex($a[0][0]), bin2hex($inner[0]), bin2hex($a[1]));
$o = new stdClass; $in2 = ["k" => "\xe9", "n" => ["\xe9"]]; $o->a = &$in2;
mb_convert_variables('UTF-8', 'ISO-8859-1', $o);
var_dump(bin2hex($o->a["k"]), bin2hex($in2["k"]), bin2hex($in2["n"][0]));
$s1 = "\xe9"; $in3 = [&$s1]; $o3 = new stdClass; $o3->a = &$in3;
mb_convert_variables('UTF-8', 'ISO-8859-1', $o3);
var_dump(bin2hex($o3->a[0]), bin2hex($in3[0]), bin2hex($s1));
--EXPECT--
object(stdClass)#1 (2) {
  ["p"]=>
  string(2) "é"
  ["q"]=>
  string(2) "é"
}
string(2) "e9"
string(3) "é!"
string(7) "changed"
string(4) "c3a9"
string(2) "e9"
string(2) "é"
string(4) "c3a9"
string(2) "e9"
string(4) "c3a9"
string(4) "c3a9"
Cannot assign array to property T::$s of type string
done
string(4) "c3a9"
string(4) "c3a9"
string(4) "c3a9"
string(4) "c3a9"
string(4) "c3a9"
string(4) "c3a9"
string(4) "c3a9"
string(4) "c3a9"
string(2) "e9"
