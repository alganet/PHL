--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_set_chunk_size(1): reads skip the buffer and reach the wrapper with the size asked
--FILE--
<?php
/* php's _php_stream_read() bypasses the read buffer when the chunk size is one
 * (and no read filter is attached): the wrapper is asked for the caller's whole
 * length in one read, and the buffer never grows -- so a later, larger chunk
 * size fills exactly one chunk. A whole-stream stream_get_contents() then shows
 * its own asks: what is left of a buffer sized from the stat (one chunk when
 * there is none), grown a chunk at a time, until a read answers nothing. This
 * engine filled its buffer a byte at a time and asked one more than a chunk. */
class CsoWrapper {
    public $context;
    private $csoLeft;
    function stream_open($path, $mode, $options, &$opened_path) {
        $this->csoLeft = (int)parse_url($path, PHP_URL_HOST);
        return true;
    }
    function stream_eof() { return $this->csoLeft <= 0; }
    function stream_read($count) {
        $csoN = min($count, $this->csoLeft);
        $this->csoLeft -= $csoN;
        echo "  read($count) -> $csoN\n";
        return str_repeat('a', $csoN);
    }
}
stream_wrapper_register('cso', 'CsoWrapper');

$csoF = fopen('cso://100000', 'r');
echo "chunk ", stream_set_chunk_size($csoF, 1), " -> 1\n";
echo strlen(fread($csoF, 10000)), "\n";
echo "chunk ", stream_set_chunk_size($csoF, 100), " -> 100\n";
echo strlen(fread($csoF, 250)), "\n";
echo strlen(fread($csoF, 50)), "\n";
echo strlen(fread($csoF, 50)), "\n";

$csoG = fopen('cso://20000', 'r');
stream_set_chunk_size($csoG, 1);
echo strlen(@stream_get_contents($csoG)), "\n";

$csoH = fopen('cso://30', 'r');
stream_set_chunk_size($csoH, 1);
echo strlen(stream_get_contents($csoH, 100)), "\n";
?>
--EXPECT--
chunk 8192 -> 1
  read(10000) -> 10000
10000
chunk 1 -> 100
  read(100) -> 100
100
  read(100) -> 100
50
50
  read(8192) -> 8192
  read(8192) -> 8192
  read(8192) -> 3616
  read(4576) -> 0
20000
  read(100) -> 30
30
