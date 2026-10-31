--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper is read through php's read buffer
--FILE--
<?php
/* php reads a userland stream through its read buffer, and the wrapper sees
 * it: stream_read() is asked for what one fill of the buffer wants -- 8192, or
 * the buffer's free space once stream_set_chunk_size() or stream_get_line()
 * changed it -- never for what the script asked, and fread() answers after
 * that one fill. A forward seek that lands inside the buffer never reaches
 * stream_seek(); a write after a buffered read first puts the wrapper back at
 * the script's position, absolutely. Below four chunks, a length-limited
 * stream_get_contents() or file_get_contents() asks stream_eof() before every
 * read. A wrapper that answers more than it was asked for is warned about. */
set_error_handler(function ($n, $s) { echo "\n  ERR[$n] $s\n"; return true; });
class W {
  public $context;
  public static $data = '';
  public static $max = 3000;
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) {
    $r = substr(self::$data, $this->pos, min($n, self::$max));
    echo "[read $n -> ", strlen($r), "]";
    $this->pos += strlen($r);
    return $r;
  }
  function stream_write($d) {
    echo "[write ", strlen($d), " at {$this->pos}]";
    self::$data = substr_replace(self::$data, $d, $this->pos, strlen($d));
    $this->pos += strlen($d);
    return strlen($d);
  }
  function stream_eof() { $e = $this->pos >= strlen(self::$data); echo "[eof ", (int)$e, "]"; return $e; }
  function stream_seek($o, $w) { echo "[seek $o $w]"; $this->pos = $o; return true; }
  function stream_tell() { return $this->pos; }
  function stream_stat() { return []; }
}
class Greedy extends W {
  function stream_read($n) { echo "[read $n]"; return str_repeat('g', $n + 3); }
  function stream_eof() { return false; }
}
stream_wrapper_register('buf', 'W');
stream_wrapper_register('greedy', 'Greedy');
function t($name, $fn, $mode = 'r') {
  W::$data = implode('', array_map(fn($i) => "row$i,a,b\n", range(1, 1200)));
  echo "-- $name: ";
  $f = fopen('buf://x', $mode);
  $r = $fn($f);
  echo "\n   => ", json_encode($r), " tell=", ftell($f), "\n";
  fclose($f);
}
t('fread 10, 10', fn($f) => [fread($f, 10), fread($f, 10)]);
t('fread past the buffer', fn($f) => [strlen(fread($f, 10)), strlen(fread($f, 9000))]);
t('fgets, with and without a length', fn($f) => [fgets($f), fgets($f, 4), fgets($f)]);
t('fgetc', fn($f) => [fgetc($f), fgetc($f)]);
t('fread then fgets', fn($f) => [fread($f, 1), fgets($f)]);
t('stream_get_line grows the buffer', fn($f) => [stream_get_line($f, 100, ','), strlen(stream_get_line($f, 10000, 'zzz'))]);
t('stream_get_contents 5000', fn($f) => [fread($f, 2), strlen(stream_get_contents($f, 5000))]);
t('stream_get_contents all', fn($f) => strlen(stream_get_contents($f)));
t('chunk 100 before reading', fn($f) => [stream_set_chunk_size($f, 100), strlen(fread($f, 10)), strlen(fread($f, 500))]);
t('chunk 100 after reading', fn($f) => [strlen(fread($f, 10)), stream_set_chunk_size($f, 100), strlen(fread($f, 5000)), strlen(fread($f, 5000))]);
t('chunk 20000 after reading', fn($f) => [strlen(fread($f, 10)), stream_set_chunk_size($f, 20000), strlen(fread($f, 5000)), strlen(fread($f, 50000))]);
t('seek forward inside the buffer', fn($f) => [fread($f, 10), fseek($f, 100), fread($f, 5), fseek($f, 5, SEEK_CUR), fread($f, 5)]);
t('seek back, and past the buffer', fn($f) => [fread($f, 10), fseek($f, 2), fread($f, 3), fseek($f, 9000), fread($f, 3)]);
t('write after fread', fn($f) => [fread($f, 5), fwrite($f, 'XY'), fread($f, 5), substr(W::$data, 0, 12)], 'r+');
t('write after fgets', fn($f) => [fgets($f), fwrite($f, 'XY'), fgets($f), substr(W::$data, 0, 20)], 'r+');
echo "-- file_get_contents with a length: ";
var_dump(strlen(file_get_contents('buf://x', false, null, 0, 7000)));
echo "-- greedy: ";
$f = fopen('greedy://x', 'r'); var_dump(strlen(fread($f, 10))); var_dump(fgetc($f));
echo "done\n";
--EXPECT--
-- fread 10, 10: [read 8192 -> 3000][eof 0]
   => ["row1,a,b\nr","ow2,a,b\nro"] tell=20
-- fread past the buffer: [read 8192 -> 3000][eof 0][read 8192 -> 3000][eof 0]
   => [10,5990] tell=6000
-- fgets, with and without a length: [read 8192 -> 3000][eof 0]
   => ["row1,a,b\n","row","2,a,b\n"] tell=18
-- fgetc: [read 8192 -> 3000][eof 0]
   => ["r","o"] tell=2
-- fread then fgets: [read 8192 -> 3000][eof 0]
   => ["r","ow1,a,b\n"] tell=9
-- stream_get_line grows the buffer: [read 8192 -> 3000][eof 0][read 13389 -> 3000][eof 0][read 10389 -> 3000][eof 0][read 15581 -> 3000][eof 0]
   => ["row1",10000] tell=10005
-- stream_get_contents 5000: [read 8192 -> 3000][eof 0][read 8192 -> 3000][eof 0]
   => ["ro",5000] tell=5002
-- stream_get_contents all: [read 8192 -> 3000][eof 0][read 8192 -> 3000][eof 0][read 8192 -> 3000][eof 0][read 8192 -> 3000][eof 0][read 8192 -> 1293][eof 1][read 8192 -> 0][eof 1]
   => 13293 tell=13293
-- chunk 100 before reading: [read 100 -> 100][eof 0][read 100 -> 100][eof 0]
   => [8192,10,190] tell=200
-- chunk 100 after reading: [read 8192 -> 3000][eof 0][read 5192 -> 3000][eof 0][read 2192 -> 2192][eof 0]
   => [10,8192,5000,3182] tell=8192
-- chunk 20000 after reading: [read 8192 -> 3000][eof 0][read 28192 -> 3000][eof 0][read 25192 -> 3000][eof 0]
   => [10,8192,5000,3990] tell=9000
-- seek forward inside the buffer: [read 8192 -> 3000][eof 0]
   => ["row1,a,b\nr",0,"\nrow1",0,"\nrow1"] tell=115
-- seek back, and past the buffer: [read 8192 -> 3000][eof 0][seek 2 0][read 8192 -> 3000][eof 0][seek 9000 0][read 8192 -> 3000][eof 0]
   => ["row1,a,b\nr",0,"w1,",0,"row"] tell=9003
-- write after fread: [read 8192 -> 3000][eof 0][seek 5 0][write 2 at 5][read 8192 -> 3000][eof 0]
   => ["row1,",2,"b\nrow","row1,XYb\nrow"] tell=12
-- write after fgets: [read 8192 -> 3000][eof 0][seek 9 0][write 2 at 9][read 8192 -> 3000][eof 0]
   => ["row1,a,b\n",2,"w2,a,b\n","row1,a,b\nXYw2,a,b\nro"] tell=18
-- file_get_contents with a length: [eof 0][read 8192 -> 3000][eof 0][eof 0][read 8192 -> 3000][eof 0][eof 0][read 8192 -> 3000][eof 0]int(7000)
-- greedy: [read 8192]
  ERR[2] fread(): Greedy::stream_read - read 3 bytes more data than requested (8195 read, 8192 max) - excess data will be lost
int(10)
string(1) "g"
done
