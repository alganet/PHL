--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ftruncate() asks a userland wrapper's stream_truncate
--FILE--
<?php
/* php's ftruncate() on a userland stream calls streamWrapper::stream_truncate()
 * with the new size. A class without the method cannot truncate at all --
 * "Can't truncate this stream!" -- and an answer must be a bool: true
 * succeeds, false fails silently, anything else is php's `value must be of
 * type bool` warning and a failure. Truncating moves nothing: the position
 * and what was read ahead stay. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class T {
  public $context;
  public static $ans = true;
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { $r = substr("0123456789", $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= 10; }
  function stream_truncate($n) {
    echo "[truncate ", var_export($n, true), "]";
    if (self::$ans instanceof Exception) throw self::$ans;
    return self::$ans;
  }
  function url_stat($p, $f) { return ['mode' => 0100644]; }
}
class NoTrunc {
  public $context;
  function stream_open($p, $m, $o, &$op) { return true; }
}
stream_wrapper_register('tr', 'T');
stream_wrapper_register('nt', 'NoTrunc');
foreach ([true, false, null, 1, 'yes', [], new Exception('truncate threw')] as $a) {
  T::$ans = $a;
  echo "-- ", is_object($a) ? 'throws' : json_encode($a), ": ";
  $f = fopen('tr://x', 'r+');
  try { var_dump(ftruncate($f, 5)); } catch (Exception $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
T::$ans = true;
echo "-- sizes: "; $f = fopen('tr://x', 'r+'); var_dump(ftruncate($f, 0), ftruncate($f, 2147483647));
try { ftruncate($f, -1); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
echo "-- position and buffer stay: "; $f = fopen('tr://x', 'r+'); var_dump(fread($f, 3), ftruncate($f, 1), ftell($f), fread($f, 3));
echo "-- no stream_truncate: "; $f = fopen('nt://x', 'r+'); var_dump(ftruncate($f, 5));
echo "-- SplFileObject: "; $o = new SplFileObject('tr://x', 'r+'); var_dump($o->ftruncate(2));
echo "done\n";
--EXPECT--
-- true: [truncate 5]bool(true)
-- false: [truncate 5]bool(false)
-- null: [truncate 5]  ERR[2] ftruncate(): T::stream_truncate value must be of type bool, null given
bool(false)
-- 1: [truncate 5]  ERR[2] ftruncate(): T::stream_truncate value must be of type bool, int given
bool(false)
-- "yes": [truncate 5]  ERR[2] ftruncate(): T::stream_truncate value must be of type bool, string given
bool(false)
-- []: [truncate 5]  ERR[2] ftruncate(): T::stream_truncate value must be of type bool, array given
bool(false)
-- throws: [truncate 5]Exception: truncate threw
-- sizes: [truncate 0][truncate 2147483647]bool(true)
bool(true)
ftruncate(): Argument #2 ($size) must be greater than or equal to 0
-- position and buffer stay: [truncate 1]string(3) "012"
bool(true)
int(3)
string(3) "345"
-- no stream_truncate:   ERR[2] ftruncate(): Can't truncate this stream!
bool(false)
-- SplFileObject: [truncate 2]bool(true)
done
