--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fstat() and a whole-stream read ask a userland wrapper's stream_stat
--FILE--
<?php
/* php's fstat() on a userland stream calls streamWrapper::stream_stat() and
 * reads the thirteen NAMED fields of the array it answers (the numeric ones
 * are ignored, a missing one reads 0); anything but an array is false, and a
 * class without the method is php's `is not implemented!` warning. A
 * whole-stream read -- file_get_contents(), stream_get_contents(), file() --
 * stats the stream first to size its buffer, and file() reads until a read
 * answers nothing, whatever stream_eof() said. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class W {
  public $context;
  public static $stat;
  public static $src = "one\ntwo\n";
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { echo "[read]"; $r = substr(self::$src, $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
  function stream_stat() {
    echo "[stat]";
    if (self::$stat instanceof Exception) throw self::$stat;
    return self::$stat;
  }
  function url_stat($p, $f) { return ['mode' => 0100644, 'size' => strlen(self::$src)]; }
}
class Bare {
  public $context;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { return ''; }
  function stream_eof() { return true; }
}
stream_wrapper_register('ww', 'W');
stream_wrapper_register('bare', 'Bare');
$answers = [
  'named' => ['size' => 42, 'mode' => 0100644, 'mtime' => 1700000000],
  'numeric only' => [7 => 42, 2 => 0100644],
  'strings' => ['size' => '12', 'uid' => '7x'],
  'empty' => [],
  'false' => false,
  'string' => 'x',
  'null' => null,
  'throws' => new Exception('stat threw'),
];
foreach ($answers as $k => $a) {
  W::$stat = $a;
  echo "-- fstat $k: ";
  $f = fopen('ww://x', 'r');
  try {
    $r = fstat($f);
    echo is_array($r) ? json_encode(array_slice($r, 13, 11)) : json_encode($r), "\n";
  } catch (Exception $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
  }
  fclose($f);
}
echo "-- no stream_stat: "; $f = fopen('bare://x', 'r'); var_dump(fstat($f));
W::$stat = ['size' => 8];
echo "-- file_get_contents: "; var_dump(file_get_contents('ww://x'));
echo "-- file_get_contents 5: "; var_dump(file_get_contents('ww://x', false, null, 0, 5));
echo "-- file: "; var_dump(file('ww://x', FILE_IGNORE_NEW_LINES));
echo "-- stream_get_contents: "; $f = fopen('ww://x', 'r'); var_dump(stream_get_contents($f));
echo "-- stream_get_contents 5: "; $f = fopen('ww://x', 'r'); var_dump(stream_get_contents($f, 5));
echo "-- SplFileObject::fstat: "; $o = new SplFileObject('ww://x'); var_dump($o->fstat()['size']);
echo "-- file() of a wrapper without stream_stat: "; var_dump(file('bare://x'));
echo "done\n";
--EXPECT--
-- fstat named: [stat]{"dev":0,"ino":0,"mode":33188,"nlink":0,"uid":0,"gid":0,"rdev":0,"size":42,"atime":0,"mtime":1700000000,"ctime":0}
-- fstat numeric only: [stat]{"dev":0,"ino":0,"mode":0,"nlink":0,"uid":0,"gid":0,"rdev":0,"size":0,"atime":0,"mtime":0,"ctime":0}
-- fstat strings: [stat]{"dev":0,"ino":0,"mode":0,"nlink":0,"uid":7,"gid":0,"rdev":0,"size":12,"atime":0,"mtime":0,"ctime":0}
-- fstat empty: [stat]{"dev":0,"ino":0,"mode":0,"nlink":0,"uid":0,"gid":0,"rdev":0,"size":0,"atime":0,"mtime":0,"ctime":0}
-- fstat false: [stat]false
-- fstat string: [stat]false
-- fstat null: [stat]false
-- fstat throws: [stat]Exception: stat threw
-- no stream_stat:   ERR[2] fstat(): Bare::stream_stat is not implemented!
bool(false)
-- file_get_contents: [stat][read][read]string(8) "one
two
"
-- file_get_contents 5: [read]string(5) "one
t"
-- file: [stat][read][read]array(2) {
  [0]=>
  string(3) "one"
  [1]=>
  string(3) "two"
}
-- stream_get_contents: [stat][read][read]string(8) "one
two
"
-- stream_get_contents 5: [read]string(5) "one
t"
-- SplFileObject::fstat: [stat]int(8)
-- file() of a wrapper without stream_stat:   ERR[2] file(): Bare::stream_stat is not implemented!
array(0) {
}
done
