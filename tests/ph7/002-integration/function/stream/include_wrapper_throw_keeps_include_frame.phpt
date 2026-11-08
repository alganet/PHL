--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user wrapper that throws while an include reads it shows the include frame and ends the include
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
class W {
    public $context;
    public static $throwIn = 'stream_read';
    function stream_open($p, $m, $o, &$op) { return true; }
    function stream_stat() { if (self::$throwIn === 'stream_stat') throw new Exception('stat'); return []; }
    function stream_read($n) { if (self::$throwIn === 'stream_read') throw new Exception('read'); echo "read after a throw\n"; return ''; }
    function stream_eof() { return true; }
    function stream_set_option($o, $a, $b) { return false; }
}
stream_wrapper_register('wx', 'W');
function f() { include 'wx://file'; }
foreach (['stream_read', 'stream_stat'] as $where) {
    W::$throwIn = $where;
    try { f(); } catch (Exception $e) { echo $e->getMessage(), "\n", $e->getTraceAsString(), "\n"; }
    try { require 'wx://other'; } catch (Exception $e) { echo $e->getMessage(), "\n", $e->getTraceAsString(), "\n"; }
}
echo "done\n";
--EXPECTF--
read
#0 %s(12): W->stream_read(8192)
#1 %s(12): include()
#2 %s(15): f()
#3 {main}
read
#0 %s(16): W->stream_read(8192)
#1 %s(16): require()
#2 {main}
stat
#0 %s(12): W->stream_stat()
#1 %s(12): include()
#2 %s(15): f()
#3 {main}
stat
#0 %s(16): W->stream_stat()
#1 %s(16): require()
#2 {main}
done
