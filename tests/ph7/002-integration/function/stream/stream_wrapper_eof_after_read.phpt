--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper's stream_eof is asked after every read, and feof latches its answer
--FILE--
<?php
/* php's read op asks streamWrapper::stream_eof() after EVERY stream_read() --
 * the wrapper has no other way to raise the end flag -- and any truthy answer
 * raises it. feof() asks again only while the flag is down, and latches a yes;
 * stream_get_meta_data() copies the flag and asks nothing; a seek lowers it.
 * Once it is up, fgets() returns false without reading, while fread() still
 * calls stream_read(). A missing stream_eof() is a warning and an end that
 * fails the read; feof() wants a bool and calls anything else an end. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class Src {
  public $context;
  public static $chunks = [];
  public static $eof = false;
  public $i = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) {
    $r = self::$chunks[$this->i++] ?? '';
    echo "  read($n) -> ", var_export($r, true), "\n";
    return $r;
  }
  function stream_eof() {
    $e = is_callable(self::$eof) ? (self::$eof)($this->i) : self::$eof;
    echo "  eof -> ", var_export($e, true), "\n";
    return $e;
  }
  function stream_seek($o, $w) { echo "  seek($o)\n"; $this->i = 0; return true; }
  function stream_tell() { return 0; }
  function stream_stat() { return []; }
}
class NoEof {
  public $context;
  public $i = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { echo "  read($n)\n"; return $this->i++ < 2 ? "abc" : ""; }
  function stream_stat() { return []; }
}
class FalseRead extends Src {
  function stream_read($n) { echo "  read($n) -> false\n"; return false; }
}
stream_wrapper_register('src', 'Src');
stream_wrapper_register('noeof', 'NoEof');
stream_wrapper_register('fr', 'FalseRead');

echo "== every read asks, the last one raises the flag\n";
Src::$chunks = ['aaa', 'bbb']; Src::$eof = fn($i) => $i >= 2;
$f = fopen('src://x', 'r');
var_dump(fread($f, 8192));
var_dump(stream_get_meta_data($f)['eof']);
var_dump(fread($f, 8192));
var_dump(stream_get_meta_data($f)['eof']);
echo "feof, latched:\n"; var_dump(feof($f)); var_dump(feof($f));
echo "fgets stops at the flag:\n"; var_dump(fgets($f));
echo "fread still reads:\n"; var_dump(fread($f, 8192));
echo "a seek lowers it:\n"; var_dump(fseek($f, 0)); var_dump(stream_get_meta_data($f)['eof']);
var_dump(feof($f));
fclose($f);

echo "== feof asks while the flag is down\n";
Src::$chunks = []; Src::$eof = false;
$f = fopen('src://x', 'r'); var_dump(feof($f)); var_dump(feof($f));
Src::$eof = true; var_dump(feof($f)); var_dump(feof($f));
fclose($f);

echo "== any truthy answer raises it after a read\n";
foreach ([1, 'yes', [1]] as $a) {
  Src::$chunks = ['x']; Src::$eof = $a;
  $f = fopen('src://x', 'r'); var_dump(fread($f, 8192)); var_dump(stream_get_meta_data($f)['eof']); fclose($f);
}

echo "== feof wants a bool\n";
foreach ([1, 0, 'yes', null, [], 0.0] as $a) {
  Src::$chunks = []; Src::$eof = $a;
  $f = fopen('src://x', 'r'); var_dump(feof($f)); var_dump(feof($f)); fclose($f);
}

echo "== file_get_contents asks after every read\n";
Src::$chunks = ['one', 'two']; Src::$eof = fn($i) => $i >= 2;
var_dump(file_get_contents('src://x'));

echo "== no stream_eof\n";
$f = fopen('noeof://x', 'r'); var_dump(fread($f, 8192)); var_dump(feof($f)); fclose($f);
$f = fopen('noeof://x', 'r'); var_dump(feof($f)); fclose($f);
var_dump(file_get_contents('noeof://x'));

echo "== stream_read false fails the read without asking\n";
Src::$eof = false;
$f = fopen('fr://x', 'r'); var_dump(fread($f, 8192)); var_dump(stream_get_meta_data($f)['eof']); fclose($f);
echo "done\n";
--EXPECT--
== every read asks, the last one raises the flag
  read(8192) -> 'aaa'
  eof -> false
string(3) "aaa"
  eof -> false
bool(false)
  read(8192) -> 'bbb'
  eof -> true
string(3) "bbb"
bool(true)
feof, latched:
bool(true)
bool(true)
fgets stops at the flag:
bool(false)
fread still reads:
  read(8192) -> ''
  eof -> true
string(0) ""
a seek lowers it:
  seek(0)
int(0)
  eof -> false
bool(false)
  eof -> false
bool(false)
== feof asks while the flag is down
  eof -> false
bool(false)
  eof -> false
bool(false)
  eof -> true
bool(true)
bool(true)
== any truthy answer raises it after a read
  read(8192) -> 'x'
  eof -> 1
string(1) "x"
bool(true)
  read(8192) -> 'x'
  eof -> 'yes'
string(1) "x"
bool(true)
  read(8192) -> 'x'
  eof -> array (
  0 => 1,
)
string(1) "x"
bool(true)
== feof wants a bool
  eof -> 1
  ERR[2] feof(): Src::stream_eof value must be of type bool, int given
bool(true)
bool(true)
  eof -> 0
  ERR[2] feof(): Src::stream_eof value must be of type bool, int given
bool(true)
bool(true)
  eof -> 'yes'
  ERR[2] feof(): Src::stream_eof value must be of type bool, string given
bool(true)
bool(true)
  eof -> NULL
  ERR[2] feof(): Src::stream_eof value must be of type bool, null given
bool(true)
bool(true)
  eof -> array (
)
  ERR[2] feof(): Src::stream_eof value must be of type bool, array given
bool(true)
bool(true)
  eof -> 0.0
  ERR[2] feof(): Src::stream_eof value must be of type bool, float given
bool(true)
bool(true)
== file_get_contents asks after every read
  read(8192) -> 'one'
  eof -> false
  read(8192) -> 'two'
  eof -> true
  read(8192) -> ''
  eof -> true
string(6) "onetwo"
== no stream_eof
  read(8192)
  ERR[2] fread(): NoEof::stream_eof is not implemented! Assuming EOF
bool(false)
bool(true)
  ERR[2] feof(): NoEof::stream_eof is not implemented! Assuming EOF
bool(true)
  read(8192)
  ERR[2] file_get_contents(): NoEof::stream_eof is not implemented! Assuming EOF
string(0) ""
== stream_read false fails the read without asking
  read(8192) -> false
bool(false)
  eof -> false
bool(false)
done
