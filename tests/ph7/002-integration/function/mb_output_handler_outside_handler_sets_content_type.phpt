--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_output_handler() called outside an output handler sets the Content-Type through the header layer: after output, the headers-sent warning
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
header('Content-Type: text/plain');
echo "start\n";
var_dump(mb_output_handler('a', PHP_OUTPUT_HANDLER_START));
var_dump(mb_output_handler('b', 0));
ob_start(function ($s, $f) { return mb_output_handler($s, $f); });
echo "buffered\n";
ob_end_flush();
mb_http_output('pass');
var_dump(mb_output_handler('c', PHP_OUTPUT_HANDLER_START));
--EXPECTF--
start

Warning: Cannot modify header information - headers already sent by (output started at %s:3) in %s on line 4
string(1) "a"
string(1) "b"
buffered
string(1) "c"
