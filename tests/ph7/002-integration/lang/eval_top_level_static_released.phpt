--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An eval()'d top-level static goes with its unit
--DESCRIPTION--
A `static` statement at the top level of an eval()'d or included unit is that
unit's own: each compile starts it afresh. Its record, its initializer and its
value slot were kept for the rest of the run (~540 B per compile). They go with
the unit now; the value stays as long as the variable the statement bound is
there, and goes with that variable's frame, as php's does.
--FILE--
<?php
for ($i = 0; $i < 3; $i++) { eval('static $n = 0; $n++; echo "eval n=$n\n";'); }
echo "after: $n\n";
function f() { eval('static $m = 10; $m++; echo "f m=$m\n";'); return $m; }
var_dump(f(), f());
$inc = sys_get_temp_dir() . '/phl-static-unit-' . getmypid() . '.php';
file_put_contents($inc, '<?php static $c = 0; $c++; return $c;');
var_dump(include $inc, include $inc);
unlink($inc);
class D { function __destruct() { echo "D gone\n"; } }
function g() { eval('static $o = null; $o = new D;'); echo "g end\n"; }
g();
echo "after g\n";
eval('static $arr = [1, 2]; $arr[] = 3;');
var_dump($arr);
$ref = &$n;
unset($n);
var_dump($ref);
eval('static $a = 1, $b = 2; $a += $b;');
var_dump($a, $b);
for ($i = 0; $i < 200; $i++) { eval('static $sv = 0; $sv++;'); }
$m0 = memory_get_usage();
for ($i = 0; $i < 4000; $i++) { eval('static $sv = 0; $sv++;'); }
echo (memory_get_usage() - $m0) / 4000 < 16 ? "bounded\n" : "grew\n";
--EXPECT--
eval n=1
eval n=1
eval n=1
after: 1
f m=11
f m=11
int(11)
int(11)
int(1)
int(1)
g end
D gone
after g
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
}
int(1)
int(3)
int(2)
bounded
