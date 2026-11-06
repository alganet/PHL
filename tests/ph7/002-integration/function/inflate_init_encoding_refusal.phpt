--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
inflate_init() refuses an unknown encoding in its own words, after the window
--FILE--
<?php
// inflate_init() refuses an unknown encoding in its own words -- with no
// argument number -- and only after the "window" option has been checked.
$cases = [
    'bad encoding' => [42, []],
    'bad encoding, bad window' => [42, ['window' => 20]],
    'bad encoding, bad dictionary' => [42, ['dictionary' => ['']]],
    'good encoding, bad window' => [ZLIB_ENCODING_RAW, ['window' => 7]],
];
foreach ($cases as $label => [$enc, $opts]) {
    try {
        inflate_init($enc, $opts);
        echo "$label: made\n";
    } catch (ValueError $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}
// deflate_init() keeps the argument-numbered sentence
try {
    deflate_init(42);
} catch (ValueError $e) {
    echo "deflate_init: ", $e->getMessage(), "\n";
}
--EXPECT--
bad encoding: Encoding mode must be ZLIB_ENCODING_RAW, ZLIB_ENCODING_GZIP or ZLIB_ENCODING_DEFLATE
bad encoding, bad window: zlib window size (logarithm) (20) must be within 8..15
bad encoding, bad dictionary: Encoding mode must be ZLIB_ENCODING_RAW, ZLIB_ENCODING_GZIP or ZLIB_ENCODING_DEFLATE
good encoding, bad window: zlib window size (logarithm) (7) must be within 8..15
deflate_init: deflate_init(): Argument #1 ($encoding) must be one of ZLIB_ENCODING_RAW, ZLIB_ENCODING_GZIP, or ZLIB_ENCODING_DEFLATE
