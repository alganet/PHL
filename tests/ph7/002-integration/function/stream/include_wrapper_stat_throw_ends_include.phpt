--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A user wrapper whose stream_stat() throws during an include is not read afterwards
--FILE--
<?php
class W {
    public $context;
    function stream_open($p, $m, $o, &$op) { return true; }
    function stream_stat() { throw new Exception('stat threw'); }
    function stream_read($n) { echo "stream_read was called\n"; return ''; }
    function stream_eof() { return true; }
    function stream_set_option($o, $a, $b) { return false; }
}
stream_wrapper_register('wx', 'W');
try { include 'wx://a'; echo "include carried on\n"; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; }
try { $r = require 'wx://b'; echo "require carried on\n"; } catch (Exception $e) { echo "caught: ", $e->getMessage(), "\n"; }
echo "done\n";
--EXPECT--
caught: stat threw
caught: stat threw
done
