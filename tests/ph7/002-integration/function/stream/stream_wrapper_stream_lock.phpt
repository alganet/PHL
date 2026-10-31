--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
flock() asks a userland wrapper's stream_lock, and a locked write needs a lockable stream
--FILE--
<?php
/* php hands streamWrapper::stream_lock() its own operation value -- LOCK_SH 1,
 * LOCK_EX 2, LOCK_UN 3, each | LOCK_NB 4 -- and flock() is true only for a
 * true answer; a class without the method is php's `is not implemented!`
 * warning. file_put_contents() with LOCK_EX refuses a name with any scheme but
 * file:// before opening it, unless FILE_APPEND is given; then the stream must
 * pass php's support test -- stream_lock(0), which a class without the method
 * passes -- and grant the lock, or php refuses the write. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class L { public $context; static $ans = true; public $buf = '';
  function stream_open($p,$m,$o,&$op){ return true; }
  function stream_write($d){ echo "[write ", strlen($d), "]"; return strlen($d); }
  function stream_lock($op){ echo "[lock ", var_export($op, true), "]"; if (self::$ans instanceof Exception) throw self::$ans; return is_callable(self::$ans) ? (self::$ans)($op) : self::$ans; }
}
class NoLock { public $context;
  function stream_open($p,$m,$o,&$op){ return true; }
  function stream_write($d){ echo "[write ", strlen($d), "]"; return strlen($d); } }
stream_wrapper_register('lk','L'); stream_wrapper_register('nl','NoLock');
foreach ([true, false, null, 1, 0, "yes", new Exception("lock threw")] as $a) {
  L::$ans = $a; echo "== ", is_object($a) ? 'throw' : var_export($a, true), "\n";
  $f = fopen('lk://x', 'w');
  foreach ([LOCK_SH, LOCK_EX, LOCK_UN, LOCK_SH|LOCK_NB, LOCK_EX|LOCK_NB] as $op) {
    try { $wb = 'x'; $r = flock($f, $op, $wb); echo " => ", var_export($r, true), " wb=", var_export($wb, true), "\n"; } catch (Throwable $e) { echo " ", get_class($e), ": ", $e->getMessage(), "\n"; }
  }
  try { echo "fpc: "; var_dump(file_put_contents('lk://x', 'abc', LOCK_EX)); } catch (Throwable $e) { echo " ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
L::$ans = fn($op) => $op == 0 ? false : true; echo "== support test false\nfpc: "; var_dump(file_put_contents('lk://x', 'abc', LOCK_EX));
echo "== bad ops\n"; $f = fopen('lk://x', 'w'); foreach ([0, 4, 5, 8, -1] as $op) { try { var_dump(flock($f, $op)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
echo "== no lock\n"; $f = fopen('nl://x', 'w'); var_dump(flock($f, LOCK_EX)); echo "fpc: "; var_dump(file_put_contents('nl://x', 'abc', LOCK_EX));
echo "== spl\n"; class LS extends L { function url_stat($p,$f){ return ['mode'=>0100644]; } } stream_wrapper_register('ls','LS'); L::$ans = true; $o = new SplFileObject('ls://x', 'w'); var_dump($o->flock(LOCK_EX));
echo "== locked writes to other streams\n";
$d = sys_get_temp_dir() . '/phl_lk_' . getmypid();
foreach (['php://memory', 'php://temp', 'data://text/plain,x', $d, 'compress.zlib://' . $d . '.gz'] as $n) {
  foreach ([LOCK_EX, LOCK_EX|FILE_APPEND] as $fl) {
    echo str_replace($d, 'D', $n), " ", $fl, ": "; var_dump(file_put_contents($n, "abc", $fl));
  }
}
var_dump(file_get_contents($d));
@unlink($d); @unlink($d . '.gz');
echo "done\n";
--EXPECT--
== true
[lock 1] => true wb=0
[lock 2] => true wb=0
[lock 3] => true wb=0
[lock 5] => true wb=0
[lock 6] => true wb=0
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== false
[lock 1] => false wb=0
[lock 2] => false wb=0
[lock 3] => false wb=0
[lock 5] => false wb=0
[lock 6] => false wb=0
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== NULL
[lock 1] => false wb=0
[lock 2] => false wb=0
[lock 3] => false wb=0
[lock 5] => false wb=0
[lock 6] => false wb=0
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== 1
[lock 1] => false wb=0
[lock 2] => false wb=0
[lock 3] => false wb=0
[lock 5] => false wb=0
[lock 6] => false wb=0
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== 0
[lock 1] => false wb=0
[lock 2] => false wb=0
[lock 3] => false wb=0
[lock 5] => false wb=0
[lock 6] => false wb=0
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== 'yes'
[lock 1] => false wb=0
[lock 2] => false wb=0
[lock 3] => false wb=0
[lock 5] => false wb=0
[lock 6] => false wb=0
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== throw
[lock 1] Exception: lock threw
[lock 2] Exception: lock threw
[lock 3] Exception: lock threw
[lock 5] Exception: lock threw
[lock 6] Exception: lock threw
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== support test false
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== bad ops
ValueError: flock(): Argument #2 ($operation) must be one of LOCK_SH, LOCK_EX, or LOCK_UN
ValueError: flock(): Argument #2 ($operation) must be one of LOCK_SH, LOCK_EX, or LOCK_UN
[lock 5]bool(true)
ValueError: flock(): Argument #2 ($operation) must be one of LOCK_SH, LOCK_EX, or LOCK_UN
[lock 7]bool(true)
== no lock
  ERR[2] flock(): NoLock::stream_lock is not implemented!
bool(false)
fpc:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
== spl
[lock 2]bool(true)
== locked writes to other streams
php://memory 2:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
php://memory 10:   ERR[2] file_put_contents(): Exclusive locks are not supported for this stream
bool(false)
php://temp 2:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
php://temp 10:   ERR[2] file_put_contents(): Exclusive locks are not supported for this stream
bool(false)
data://text/plain,x 2:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
data://text/plain,x 10:   ERR[2] file_put_contents(): Exclusive locks are not supported for this stream
bool(false)
D 2: int(3)
D 10: int(3)
compress.zlib://D.gz 2:   ERR[2] file_put_contents(): Exclusive locks may only be set for regular files
bool(false)
compress.zlib://D.gz 10: int(3)
string(6) "abcabc"
done
