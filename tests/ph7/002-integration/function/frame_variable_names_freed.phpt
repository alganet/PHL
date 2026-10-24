--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A function frame frees the variable names it copied -- an argument past the formals, a dynamic $$name, an extract()ed key, by value or by reference -- so calling such a function does not grow memory, and the names still work while it runs
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
function one($b) { return $b; }
echo 'argument past the formals: ', flat(function () { one('x', 1, 2); }), "\n";
echo 'through call_user_func: ', flat(function () { call_user_func('one', 'x', 1); }), "\n";
echo 'output handler: ', flat(function () { ob_start('one'); echo 'x'; ob_end_clean(); }), "\n";
echo 'dynamic variable: ', flat(function () { $n = 'name'; $$n = 1; }), "\n";
echo 'extract(): ', flat(function () { extract(['a' => 1, 'b' => 2]); }), "\n";
echo 'extract(EXTR_REFS): ', flat(function () { $arr = ['q' => 1, 'r' => 2]; extract($arr, EXTR_REFS); }), "\n";
/* the names still work while the frame lives */
function many() { return func_get_args(); }
var_dump(many(1, 2, 3));
function dyn() { $n = 'v'; $$n = 'set'; extract(['w' => 'too']); return compact('v', 'w') + get_defined_vars(); }
var_dump(dyn());
function keep() { $n = 'r'; $$n = 1; $a = [&$$n]; $$n = 2; return $a; }
var_dump(keep());
--EXPECT--
argument past the formals: flat
through call_user_func: flat
output handler: flat
dynamic variable: flat
extract(): flat
extract(EXTR_REFS): flat
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
}
array(3) {
  ["v"]=>
  string(3) "set"
  ["w"]=>
  string(3) "too"
  ["n"]=>
  string(1) "v"
}
array(1) {
  [0]=>
  int(2)
}
