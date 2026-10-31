--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The stream_set_* family asks a userland wrapper's stream_set_option
--FILE--
<?php
/* stream_set_blocking(), stream_set_timeout(), stream_set_write_buffer() and
 * stream_set_read_buffer() on a userland stream call
 * streamWrapper::stream_set_option() with php's option number -- 1 blocking,
 * 2 read buffer, 3 write buffer, 4 read timeout -- and two values: the mode
 * and NULL; the seconds and microseconds (whole seconds folded out of the
 * latter); a size of 0 as "no buffering" with the C library's BUFSIZ, any
 * other as "full" with that size. A truthy answer is success; anything else,
 * or a throw, is failure; a class without the method is php's `is not
 * implemented!` warning. php never falls back to its own handling, so the
 * read buffer stays. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class O {
  public $context;
  public static $ans = true;
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { echo "[read $n]"; $r = substr("0123456789", $this->pos, 4); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= 10; }
  function stream_set_option($o, $a1, $a2) {
    // a size of 0 comes with the C library's BUFSIZ, which is per platform
    if (($o == 2 || $o == 3) && $a1 === 0) $a2 = 'BUFSIZ';
    echo "[set_option ", json_encode([$o, $a1, $a2]), "]";
    if (self::$ans instanceof Exception) throw self::$ans;
    return self::$ans;
  }
}
class NoOpt {
  public $context;
  function stream_open($p, $m, $o, &$op) { return true; }
}
stream_wrapper_register('opt', 'O');
stream_wrapper_register('noopt', 'NoOpt');
$calls = [
  'blocking off' => fn($f) => stream_set_blocking($f, false),
  'blocking on' => fn($f) => stream_set_blocking($f, true),
  'timeout 3' => fn($f) => stream_set_timeout($f, 3),
  'timeout 3, 2500000' => fn($f) => stream_set_timeout($f, 3, 2500000),
  'timeout 1, -1500000' => fn($f) => stream_set_timeout($f, 1, -1500000),
  'write buffer 100' => fn($f) => stream_set_write_buffer($f, 100),
  'read buffer 100' => fn($f) => stream_set_read_buffer($f, 100),
];
foreach ([true, false, 1, 0, 'yes', null, new Exception('set_option threw')] as $a) {
  O::$ans = $a;
  echo "== ", is_object($a) ? 'throws' : json_encode($a), "\n";
  foreach ($calls as $k => $fn) {
    $f = fopen('opt://x', 'r');
    echo "-- $k: ";
    try { var_dump($fn($f)); } catch (Exception $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
  }
}
O::$ans = true;
echo "-- read buffer 0 keeps php's buffer: "; $f = fopen('opt://x', 'r'); var_dump(stream_set_read_buffer($f, 0), fread($f, 1), fread($f, 1));
echo "-- no stream_set_option:\n";
foreach ($calls as $k => $fn) { $f = fopen('noopt://x', 'r'); echo "$k: "; var_dump($fn($f)); }
echo "done\n";
--EXPECT--
== true
-- blocking off: [set_option [1,0,null]]bool(true)
-- blocking on: [set_option [1,1,null]]bool(true)
-- timeout 3: [set_option [4,3,0]]bool(true)
-- timeout 3, 2500000: [set_option [4,5,500000]]bool(true)
-- timeout 1, -1500000: [set_option [4,0,-500000]]bool(true)
-- write buffer 100: [set_option [3,2,100]]int(0)
-- read buffer 100: [set_option [2,2,100]]int(0)
== false
-- blocking off: [set_option [1,0,null]]bool(false)
-- blocking on: [set_option [1,1,null]]bool(false)
-- timeout 3: [set_option [4,3,0]]bool(false)
-- timeout 3, 2500000: [set_option [4,5,500000]]bool(false)
-- timeout 1, -1500000: [set_option [4,0,-500000]]bool(false)
-- write buffer 100: [set_option [3,2,100]]int(-1)
-- read buffer 100: [set_option [2,2,100]]int(-1)
== 1
-- blocking off: [set_option [1,0,null]]bool(true)
-- blocking on: [set_option [1,1,null]]bool(true)
-- timeout 3: [set_option [4,3,0]]bool(true)
-- timeout 3, 2500000: [set_option [4,5,500000]]bool(true)
-- timeout 1, -1500000: [set_option [4,0,-500000]]bool(true)
-- write buffer 100: [set_option [3,2,100]]int(0)
-- read buffer 100: [set_option [2,2,100]]int(0)
== 0
-- blocking off: [set_option [1,0,null]]bool(false)
-- blocking on: [set_option [1,1,null]]bool(false)
-- timeout 3: [set_option [4,3,0]]bool(false)
-- timeout 3, 2500000: [set_option [4,5,500000]]bool(false)
-- timeout 1, -1500000: [set_option [4,0,-500000]]bool(false)
-- write buffer 100: [set_option [3,2,100]]int(-1)
-- read buffer 100: [set_option [2,2,100]]int(-1)
== "yes"
-- blocking off: [set_option [1,0,null]]bool(true)
-- blocking on: [set_option [1,1,null]]bool(true)
-- timeout 3: [set_option [4,3,0]]bool(true)
-- timeout 3, 2500000: [set_option [4,5,500000]]bool(true)
-- timeout 1, -1500000: [set_option [4,0,-500000]]bool(true)
-- write buffer 100: [set_option [3,2,100]]int(0)
-- read buffer 100: [set_option [2,2,100]]int(0)
== null
-- blocking off: [set_option [1,0,null]]bool(false)
-- blocking on: [set_option [1,1,null]]bool(false)
-- timeout 3: [set_option [4,3,0]]bool(false)
-- timeout 3, 2500000: [set_option [4,5,500000]]bool(false)
-- timeout 1, -1500000: [set_option [4,0,-500000]]bool(false)
-- write buffer 100: [set_option [3,2,100]]int(-1)
-- read buffer 100: [set_option [2,2,100]]int(-1)
== throws
-- blocking off: [set_option [1,0,null]]Exception: set_option threw
-- blocking on: [set_option [1,1,null]]Exception: set_option threw
-- timeout 3: [set_option [4,3,0]]Exception: set_option threw
-- timeout 3, 2500000: [set_option [4,5,500000]]Exception: set_option threw
-- timeout 1, -1500000: [set_option [4,0,-500000]]Exception: set_option threw
-- write buffer 100: [set_option [3,2,100]]Exception: set_option threw
-- read buffer 100: [set_option [2,2,100]]Exception: set_option threw
-- read buffer 0 keeps php's buffer: [set_option [2,0,"BUFSIZ"]][read 8192]int(0)
string(1) "0"
string(1) "1"
-- no stream_set_option:
blocking off:   ERR[2] stream_set_blocking(): NoOpt::stream_set_option is not implemented!
bool(false)
blocking on:   ERR[2] stream_set_blocking(): NoOpt::stream_set_option is not implemented!
bool(false)
timeout 3:   ERR[2] stream_set_timeout(): NoOpt::stream_set_option is not implemented!
bool(false)
timeout 3, 2500000:   ERR[2] stream_set_timeout(): NoOpt::stream_set_option is not implemented!
bool(false)
timeout 1, -1500000:   ERR[2] stream_set_timeout(): NoOpt::stream_set_option is not implemented!
bool(false)
write buffer 100:   ERR[2] stream_set_write_buffer(): NoOpt::stream_set_option is not implemented!
int(-1)
read buffer 100:   ERR[2] stream_set_read_buffer(): NoOpt::stream_set_option is not implemented!
int(-1)
done
