--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
file_put_contents() reports a short write, and writes an array one element at a time
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Short { public $context; static $less = 2;
    public function stream_open($path, $mode, $options, &$opened) { return true; }
    public function stream_write($data) { return max(0, strlen($data) - self::$less); } }
stream_wrapper_register('shortw', Short::class);
var_dump(file_put_contents('shortw://f', 'foobarbaz'));
Short::$less = 0; var_dump(file_put_contents('shortw://f', 'foobarbaz'));
Short::$less = 100; var_dump(file_put_contents('shortw://f', 'foobarbaz'));
var_dump(file_put_contents('shortw://f', ['ab', 'cd']));
var_dump(file_put_contents('shortw://f', ''));
class Count { public $context; static $calls = 0;
    public function stream_open($path, $mode, $options, &$opened) { return true; }
    public function stream_write($data) { self::$calls++; return strlen($data); } }
stream_wrapper_register('countw', Count::class);
var_dump(file_put_contents('countw://f', ['ab', '', 'cd', 5]), Count::$calls);
$f = sys_get_temp_dir() . '/phl_fpc_arr_' . getmypid();
var_dump(file_put_contents($f, ['x', 'yz', '']), file_get_contents($f)); unlink($f);
--EXPECTF--

Warning: file_put_contents(): Only 7 of 9 bytes written, possibly out of free disk space in %s on line 6
bool(false)
int(9)

Warning: file_put_contents(): Only 0 of 9 bytes written, possibly out of free disk space in %s on line 8
bool(false)

Warning: file_put_contents(): Failed to write 2 bytes to shortw://f in %s on line 9
bool(false)
int(0)
int(5)
int(3)
int(3)
string(3) "xyz"
