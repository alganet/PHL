--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An include whose file could not be read is not registered, on php's split between include and include_once
--FILE--
<?php
/* include and require register a file once it compiles, include_once and
 * require_once when they open it: a userland stream whose read fails is
 * registered by include_once, not by include. Neither registers a directory,
 * which the plain-file open refuses outright. */
class Unreadable {
    public $context;
    function stream_open($p, $m, $o, &$op) { return true; }
    function stream_read($n) { return false; }
    function stream_eof() { return false; }
    function stream_set_option($o, $a, $b) { return false; }
    function stream_stat() { return []; }
}
stream_wrapper_register('unreadable', 'Unreadable');
$dir = sys_get_temp_dir() . '/incdir_' . getmypid();
@mkdir($dir);
$before = count(get_included_files());
echo "directory: ";
var_dump(@include $dir, @include_once $dir, @include_once $dir, count(get_included_files()) - $before);
echo "unreadable stream, include: ";
var_dump(@include 'unreadable://a', @include_once 'unreadable://a', count(get_included_files()) - $before);
echo "unreadable stream, include_once: ";
var_dump(@include_once 'unreadable://b', @include_once 'unreadable://b', count(get_included_files()) - $before);
rmdir($dir);
--EXPECT--
directory: bool(false)
bool(false)
bool(false)
int(0)
unreadable stream, include: bool(false)
bool(false)
int(1)
unreadable stream, include_once: bool(false)
bool(true)
int(2)
