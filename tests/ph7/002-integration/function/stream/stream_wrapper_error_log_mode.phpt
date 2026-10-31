--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
error_log() appends to a userland wrapper with php's mode "a"
--FILE--
<?php
/* error_log($message, 3, $destination) appends with php's plain mode "a",
 * and that is the mode string a userland wrapper's stream_open() is handed. */
class W {
  public $context;
  public static $data = '';
  function stream_open($p, $m, $o, &$op) { echo "[open $p $m $o]"; return true; }
  function stream_write($d) { self::$data .= $d; return strlen($d); }
}
stream_wrapper_register('ww', 'W');
var_dump(error_log("one\n", 3, 'ww://log'));
var_dump(error_log("two", 3, 'ww://log'));
var_dump(W::$data);
$t = tempnam(sys_get_temp_dir(), 'phl');
var_dump(error_log("a\nb", 3, $t), file_get_contents($t));
unlink($t);
--EXPECT--
[open ww://log a 0]bool(true)
[open ww://log a 0]bool(true)
string(7) "one
two"
bool(true)
string(3) "a
b"
