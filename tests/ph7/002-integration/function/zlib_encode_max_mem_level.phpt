--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The one-shot zlib encoders and the deflate filter compress with php's memory level
--FILE--
<?php
// php hands deflateInit2() zlib's MAX_MEM_LEVEL (9) for the one-shot encoders
// and the zlib.deflate filter, and the default (8) for deflate_init(). Past a
// few kilobytes that choice moves the block boundaries, so the compressed
// BYTES depend on it -- not only their size.
$text = '';
for ($i = 0; $i < 30000; ++$i) {
    $text .= $i . ' ';
}
foreach ([1, 6, 9] as $level) {
    echo "level $level: ",
        md5(gzdeflate($text, $level)), ' ',
        md5(gzcompress($text, $level)), ' ',
        md5(substr(gzencode($text, $level), 10)), ' ',   // past the gzip header's timestamp
        md5(zlib_encode($text, ZLIB_ENCODING_RAW, $level)), "\n";
}
echo 'deflate_init: ', md5(deflate_add(deflate_init(ZLIB_ENCODING_RAW, ['level' => 9]), $text, ZLIB_FINISH)), "\n";
$out = fopen('php://memory', 'w+');
$filter = stream_filter_append($out, 'zlib.deflate', STREAM_FILTER_WRITE, ['level' => 9]);
fwrite($out, $text);
stream_filter_remove($filter);
rewind($out);
echo 'zlib.deflate: ', md5(stream_get_contents($out)), "\n";
var_dump(gzinflate(gzdeflate($text, 9)) === $text);
--EXPECT--
level 1: 576cf016040e6c1bae0eaeed7f9f6de7 4d0cf6dfb367ab3c071aab340dbe9019 ee8d4fb08e73f37b55b4e369e78156f9 576cf016040e6c1bae0eaeed7f9f6de7
level 6: bbb799458d1e6d1dba3fb9b229d9cb12 d2411a6d88cf60f416a645c3e2ad59ba 53234f941de75e185bc0bbb28aed7034 bbb799458d1e6d1dba3fb9b229d9cb12
level 9: 7028fa69e022e0739030cc24087d42c0 7cfe64fe66b60cae1ea8f6342c5c9588 8bc9b500054abd063480c2dd8fdee3c1 7028fa69e022e0739030cc24087d42c0
deflate_init: d5b122f13c6af3a640ceaab931e71b58
zlib.deflate: 7028fa69e022e0739030cc24087d42c0
bool(true)
