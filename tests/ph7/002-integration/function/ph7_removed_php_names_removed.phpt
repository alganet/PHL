--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's each/fgetss/import_request_variables/strglob/delete are gone: a program may declare them
--FILE--
<?php
// php removed each(), fgetss() and import_request_variables(), and never had
// strglob() or delete(); PH7's are gone, so a program may declare every one.
$names = ['each', 'fgetss', 'import_request_variables', 'strglob', 'delete'];
foreach ($names as $n) {
    echo $n, ': ', var_export(function_exists($n), true), "\n";
}
if (!function_exists('each')) {
    function each(array &$a) { $k = key($a); if ($k === null) return false; $v = current($a); next($a); return [$k, $v]; }
}
$arr = ['x' => 1, 'y' => 2];
var_dump(each($arr), each($arr), each($arr));
var_dump(array_values(array_intersect($names, get_defined_functions()['internal'])));
// php's own neighbours stay
var_dump(function_exists('unlink'), function_exists('fnmatch'), function_exists('fgets'), function_exists('extract'));
--EXPECT--
each: false
fgetss: false
import_request_variables: false
strglob: false
delete: false
array(2) {
  [0]=>
  string(1) "x"
  [1]=>
  int(1)
}
array(2) {
  [0]=>
  string(1) "y"
  [1]=>
  int(2)
}
bool(false)
array(0) {
}
bool(true)
bool(true)
bool(true)
bool(true)
