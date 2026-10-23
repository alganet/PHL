--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DeflateContext or InflateContext goes with its object, so making and dropping contexts does not grow memory, and a context in use keeps its stream across calls
--EXTENSIONS--
zlib
--FILE--
<?php
/* A deflate/inflate context goes with its object: making and dropping them does not grow memory. */
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { $fn(); }
    return memory_get_usage() - $m > 65536 ? 'grows' : 'flat';
}
echo 'deflate: ', flat(function () { $c = deflate_init(ZLIB_ENCODING_DEFLATE); deflate_add($c, 'abc', ZLIB_FINISH); }), "\n";
echo 'inflate: ', flat(function () { $c = inflate_init(ZLIB_ENCODING_RAW); inflate_add($c, gzdeflate('abc'), ZLIB_FINISH); }), "\n";
echo 'never used: ', flat(function () { $c = deflate_init(ZLIB_ENCODING_GZIP, ['level' => 9]); }), "\n";
echo 'with a dictionary: ', flat(function () { $c = deflate_init(ZLIB_ENCODING_DEFLATE, ['dictionary' => 'abcabc']); deflate_add($c, 'abc', ZLIB_FINISH); }), "\n";
/* and a context in use keeps working across calls */
$d = deflate_init(ZLIB_ENCODING_DEFLATE);
$out = deflate_add($d, 'hello ', ZLIB_NO_FLUSH) . deflate_add($d, 'world', ZLIB_FINISH);
$i = inflate_init(ZLIB_ENCODING_DEFLATE);
var_dump(inflate_add($i, $out, ZLIB_FINISH), inflate_get_status($i));
--EXPECT--
deflate: flat
inflate: flat
never used: flat
with a dictionary: flat
string(11) "hello world"
int(1)
