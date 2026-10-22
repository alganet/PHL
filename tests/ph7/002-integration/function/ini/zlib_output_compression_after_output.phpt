--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
zlib.output_compression and zlib.output_handler cannot be changed once output has been sent
--DESCRIPTION--
php's update handlers for both directives refuse a run-time change once
anything has reached the output, with "Cannot change <name> - headers already
sent". Output held in a buffer does not count. The quantity warning about a bad
value still comes first. Before any output the change is taken. PHL took every
change.
--INI--
zlib.output_compression=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { fwrite(STDOUT, "W: $msg\n"); return true; });
$r = [];
$r[] = ini_set('zlib.output_compression', '1');
$r[] = ini_set('zlib.output_handler', 'x');
ob_start();
echo "buffered";
$r[] = ini_set('zlib.output_compression', '0');
ob_end_clean();
$r[] = ini_set('zlib.output_compression', '12abc');
echo json_encode($r), "\n";
var_dump(ini_set('zlib.output_compression', '0'), ini_set('zlib.output_handler', 'y'),
    ini_set('zlib.output_compression', 'abc'), ini_set('zlib.output_compression_level', '5'));
?>
--EXPECT--
W: Invalid "zlib.output_compression" setting. Invalid quantity "12abc": unknown multiplier "c", interpreting as "12" for backwards compatibility
["0","","1","0"]
W: ini_set(): Cannot change zlib.output_compression - headers already sent
W: ini_set(): Cannot change zlib.output_handler - headers already sent
W: Invalid "zlib.output_compression" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility
W: ini_set(): Cannot change zlib.output_compression - headers already sent
bool(false)
bool(false)
bool(false)
string(2) "-1"
