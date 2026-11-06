--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
compress.zlib:// takes the context's zlib.level for a stream it writes, and warns that a stream opened for reading cannot take one
--EXTENSIONS--
zlib
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$f = tempnam(sys_get_temp_dir(), 'phlzl');
$text = str_repeat("The quick brown fox jumps over the lazy dog. ", 200);
function size_at($level) {
    global $f, $text;
    $fp = fopen("compress.zlib://$f", 'w', false, stream_context_create(['zlib' => ['level' => $level]]));
    fwrite($fp, $text);
    fclose($fp);
    clearstatcache();
    return filesize($f);
}
$stored = size_at(0);
$fast = size_at(1);
$best = size_at(9);
var_dump($stored > strlen($text), $best < $fast, $fast < $stored);
// a stream opened for reading cannot take a level
$fp = fopen("compress.zlib://$f", 'r', false, stream_context_create(['zlib' => ['level' => 9]]));
var_dump(gzdecode(file_get_contents($f)) === $text, fread($fp, 9));
fclose($fp);
unlink($f);
?>
--EXPECTF--
bool(true)
bool(true)
bool(true)

Warning: failed setting compression level in %s on line %d
bool(true)
string(9) "The quick"
