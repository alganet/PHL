--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compress.zlib:// or gzopen() stream compresses without flushing per write and holds its output until 8 KiB or a flush; the close flushes once, then finishes
--EXTENSIONS--
zlib
--FILE--
<?php
$f = tempnam(sys_get_temp_dir(), 'phlzf');
$line = str_repeat("The quick brown fox jumps over the lazy dog. ", 14);
function sizes(callable $open, int $writes) {
    global $f, $line;
    $h = $open();
    for ($i = 0; $i < $writes; $i++) {
        fwrite($h, $line);
    }
    clearstatcache();
    $during = filesize($f);
    fclose($h);
    clearstatcache();
    return [$during, filesize($f)];
}
foreach ([1, 2, 10] as $n) {
    [$during, $after] = sizes(fn() => fopen("compress.zlib://$f", 'w'), $n);
    echo "$n writes: nothing on disk before the close: ", var_export($during === 0, true),
        ", size after: $after, gzencode: ", strlen(gzencode(str_repeat($line, $n))), "\n";
}
$h = gzopen($f, 'w');
gzwrite($h, $line);
fflush($h);                                  // a flush sends what libz holds
clearstatcache();
echo "after fflush: ", filesize($f) > 0 ? 'written' : 'empty', "\n";
gzclose($h);
var_dump(gzdecode(file_get_contents($f)) === $line);
unlink($f);
?>
--EXPECT--
1 writes: nothing on disk before the close: true, size after: 78, gzencode: 71
2 writes: nothing on disk before the close: true, size after: 82, gzencode: 76
10 writes: nothing on disk before the close: true, size after: 104, gzencode: 97
after fflush: written
bool(true)
