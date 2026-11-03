--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland stream_read() answer is cast the user-visible way
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class StrReturn {
    public $context;
    function stream_open($path, $mode, $options, &$opened) { return true; }
    function stream_stat() { return false; }
    function stream_read($n) {
        static $i = 0;
        return match ($i++) { 0 => new class { function __toString() { return "ok"; } }, 1 => ['x'], 2 => 42, default => false };
    }
    function stream_eof() { return false; }
}
stream_wrapper_register('strreturn', StrReturn::class);
$h = fopen('strreturn://x', 'r');
var_dump(fread($h, 10), fread($h, 10), fread($h, 10), fread($h, 10));
--EXPECTF--

Warning: Array to string conversion in %s on line 14
string(2) "ok"
string(5) "Array"
string(2) "42"
bool(false)
