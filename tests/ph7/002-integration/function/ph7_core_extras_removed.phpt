--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's three Core extras are gone: a program may declare their names
--FILE--
<?php
// php has debug_backtrace(), func_get_args() and get_declared_classes(); PH7's
// three Core extras are gone, so a program may declare those names.
$names = ['debug_string_backtrace', 'func_get_args_byref', 'get_defined_classes'];
foreach ($names as $n) {
    echo $n, ': ', var_export(function_exists($n), true), "\n";
}
if (!function_exists('get_defined_classes')) {
    function get_defined_classes() { return array_filter(get_declared_classes(), fn($c) => $c === 'stdClass'); }
}
var_dump(array_values(get_defined_classes()));
var_dump(array_values(array_intersect($names, array_keys((new ReflectionExtension('Core'))->getFunctions()))));
function f($a, $b) { return [func_get_args(), count(debug_backtrace())]; }
var_dump(f(1, 2));
--EXPECT--
debug_string_backtrace: false
func_get_args_byref: false
get_defined_classes: false
array(1) {
  [0]=>
  string(8) "stdClass"
}
array(0) {
}
array(2) {
  [0]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(2)
  }
  [1]=>
  int(1)
}
