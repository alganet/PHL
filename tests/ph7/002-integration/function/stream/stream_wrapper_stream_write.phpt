--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper is written in chunks until stream_write stops taking them
--FILE--
<?php
/* php writes a userland stream in pieces of its chunk size, and asks again
 * while each piece is taken at least in part -- a stream_write() that answers
 * 1 is called for the rest. The first answer of 0 or less ends the write: the
 * bytes written so far, or that answer when there were none (false when it is
 * negative). A false answer, a throw or a class without the method (php's
 * `is not implemented!` warning) fails it; anything else is taken as an int,
 * and an answer past what was handed over is php's `wrote N bytes more data
 * than requested` warning and the length itself. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
class W {
  public $context;
  public static $ans;
  public $n = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_write($d) {
    $this->n++;
    $a = is_callable(self::$ans) ? (self::$ans)(strlen($d), $this->n) : self::$ans;
    echo "[write ", strlen($d), " -> ", json_encode($a), "]";
    if ($a instanceof Exception) throw $a;
    return $a;
  }
}
class NoWrite { public $context; function stream_open($p, $m, $o, &$op) { return true; } }
stream_wrapper_register('wr', 'W');
stream_wrapper_register('nw', 'NoWrite');
$answers = [
  'all' => fn($n) => $n,
  'one at a time' => fn($n) => 1,
  'half then zero' => fn($n, $i) => $i == 1 ? intdiv($n, 2) : 0,
  'zero' => 0,
  'false' => false,
  'true' => true,
  'null' => null,
  'numeric string' => '2',
  'string' => 'abc',
  'float' => 2.7,
  'negative' => -5,
  'too many' => fn($n) => $n + 5,
  'throws' => new Exception('write threw'),
];
foreach ($answers as $k => $a) {
  W::$ans = $a;
  echo "-- $k: ";
  $f = fopen('wr://x', 'w');
  try { var_dump(fwrite($f, 'abcde')); echo "   tell=", ftell($f), "\n"; } catch (Exception $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
W::$ans = fn($n) => $n;
echo "-- 20000 bytes: "; $f = fopen('wr://x', 'w'); var_dump(fwrite($f, str_repeat('x', 20000)));
echo "-- chunk 100: "; $f = fopen('wr://x', 'w'); stream_set_chunk_size($f, 100); var_dump(fwrite($f, str_repeat('x', 250)));
echo "-- length 3: "; $f = fopen('wr://x', 'w'); var_dump(fwrite($f, 'abcde', 3));
echo "-- empty: "; $f = fopen('wr://x', 'w'); var_dump(fwrite($f, ''));
echo "-- fputs: "; $f = fopen('wr://x', 'w'); var_dump(fputs($f, 'ab'));
echo "-- fprintf: "; $f = fopen('wr://x', 'w'); var_dump(fprintf($f, '%s-%d', 'a', 5));
echo "-- file_put_contents: "; var_dump(file_put_contents('wr://x', str_repeat('y', 9000)));
echo "-- stream_copy_to_stream: "; $src = fopen('php://memory', 'w+'); fwrite($src, str_repeat('z', 10000)); rewind($src); $f = fopen('wr://x', 'w'); var_dump(stream_copy_to_stream($src, $f));
echo "-- no stream_write: "; $f = fopen('nw://x', 'w'); var_dump(fwrite($f, 'abc'));
echo "-- fpc no stream_write: "; var_dump(file_put_contents('nw://x', 'abc'));
echo "done\n";
--EXPECT--
-- all: [write 5 -> 5]int(5)
   tell=5
-- one at a time: [write 5 -> 1][write 4 -> 1][write 3 -> 1][write 2 -> 1][write 1 -> 1]int(5)
   tell=5
-- half then zero: [write 5 -> 2][write 3 -> 0]int(2)
   tell=2
-- zero: [write 5 -> 0]int(0)
   tell=0
-- false: [write 5 -> false]bool(false)
   tell=0
-- true: [write 5 -> true][write 4 -> true][write 3 -> true][write 2 -> true][write 1 -> true]int(5)
   tell=5
-- null: [write 5 -> null]int(0)
   tell=0
-- numeric string: [write 5 -> "2"][write 3 -> "2"][write 1 -> "2"]  ERR[2] fwrite(): W::stream_write wrote 1 bytes more data than requested (2 written, 1 max)
int(5)
   tell=5
-- string: [write 5 -> "abc"]int(0)
   tell=0
-- float: [write 5 -> 2.7][write 3 -> 2.7][write 1 -> 2.7]  ERR[2] fwrite(): W::stream_write wrote 1 bytes more data than requested (2 written, 1 max)
int(5)
   tell=5
-- negative: [write 5 -> -5]bool(false)
   tell=0
-- too many: [write 5 -> 10]  ERR[2] fwrite(): W::stream_write wrote 5 bytes more data than requested (10 written, 5 max)
int(5)
   tell=5
-- throws: [write 5 -> {}]Exception: write threw
-- 20000 bytes: [write 8192 -> 8192][write 8192 -> 8192][write 3616 -> 3616]int(20000)
-- chunk 100: [write 100 -> 100][write 100 -> 100][write 50 -> 50]int(250)
-- length 3: [write 3 -> 3]int(3)
-- empty: int(0)
-- fputs: [write 2 -> 2]int(2)
-- fprintf: [write 3 -> 3]int(3)
-- file_put_contents: [write 8192 -> 8192][write 808 -> 808]int(9000)
-- stream_copy_to_stream: [write 8192 -> 8192][write 1808 -> 1808]int(10000)
-- no stream_write:   ERR[2] fwrite(): NoWrite::stream_write is not implemented!
bool(false)
-- fpc no stream_write:   ERR[2] file_put_contents(): NoWrite::stream_write is not implemented!
bool(false)
done
