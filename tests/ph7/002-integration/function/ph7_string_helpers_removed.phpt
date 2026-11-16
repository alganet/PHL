--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's implode_recursive/join_recursive/size_format/rand_str are gone: a program may declare them
--FILE--
<?php
// php has none of implode_recursive(), join_recursive(), size_format() or
// rand_str(); PH7's are gone, so a program may declare those names
// (size_format() is WordPress's own).
$names = ['implode_recursive', 'join_recursive', 'size_format', 'rand_str'];
foreach ($names as $n) {
    echo $n, ': ', var_export(function_exists($n), true), "\n";
}
if (!function_exists('size_format')) {
    function size_format($bytes) { return $bytes >= 1024 ? round($bytes / 1024) . ' KB' : "$bytes B"; }
}
var_dump(size_format(2048), size_format(10));
var_dump(array_values(array_intersect($names, get_defined_functions()['internal'])));
--EXPECT--
implode_recursive: false
join_recursive: false
size_format: false
rand_str: false
string(4) "2 KB"
string(4) "10 B"
array(0) {
}
