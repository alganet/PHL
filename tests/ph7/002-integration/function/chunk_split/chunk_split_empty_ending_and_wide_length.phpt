--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
chunk_split() joins by an empty ending and reads its length in 64 bits
--FILE--
<?php
function show($s) { echo json_encode($s), "\n"; }
foreach (['', ' ', "\r\n", 'END'] as $e) show(chunk_split('abcdefg', 3, $e));
show(chunk_split('abc', 4294967297, '|'));
show(chunk_split('abc', PHP_INT_MAX));
show(chunk_split('', 1, '|'));
show(chunk_split('', 5, ''));
show(chunk_split('abcdef', 3, ''));
show(chunk_split('abc', 3, '-'));
try { chunk_split('a', -4294967295); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
"abcdefg"
"abc def g "
"abc\r\ndef\r\ng\r\n"
"abcENDdefENDgEND"
"abc|"
"abc\r\n"
"|"
""
"abcdef"
"abc-"
chunk_split(): Argument #2 ($length) must be greater than 0
