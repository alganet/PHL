--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
zlib.deflate writes a sync block on a seek or fflush() only when something was written since the last one
--EXTENSIONS--
zlib
--FILE--
<?php
$s = fopen('php://memory', 'w+b');
$f = stream_filter_append($s, 'zlib.deflate', STREAM_FILTER_WRITE, ['window' => 31]);
rewind($s);                                 // nothing written yet: nothing to flush
var_dump(strlen(stream_get_contents($s, -1, 0)));
fseek($s, 0, SEEK_END);
fwrite($s, str_repeat('abcdefgh', 100));
fflush($s);                                 // something written: a sync block
$after = strlen(stream_get_contents($s, -1, 0));
fseek($s, 0, SEEK_END);
fflush($s);                                 // nothing new since: no second block
var_dump($after === strlen(stream_get_contents($s, -1, 0)));
fseek($s, 0, SEEK_END);
stream_filter_remove($f);
rewind($s);
var_dump(gzdecode(stream_get_contents($s)) === str_repeat('abcdefgh', 100));
?>
--EXPECT--
int(0)
bool(true)
bool(true)
