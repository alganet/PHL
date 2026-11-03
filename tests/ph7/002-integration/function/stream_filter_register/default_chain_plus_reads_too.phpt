--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_filter_append() with no chain: a '+' in the stream's mode places the READ chain as well as the write one
--FILE--
<?php
/* php places the read chain for an 'r' OR a '+' in the handle's mode, and the
 * write chain for 'w', 'a' or '+'. This engine gave '+' to the write chain
 * only, so a filter on php://memory or php://temp (whose mode is always "w+b")
 * or a file opened "w+", "x+" or "c+" never touched what was read back. */
$dpTmp = sys_get_temp_dir() . '/phl_dp_' . getmypid();
$dpOpeners = [
    'php://memory' => fn() => fopen('php://memory', 'r+'),
    'php://temp' => fn() => fopen('php://temp', 'r+'),
    'w+' => fn() => fopen($dpTmp, 'w+'),
    'x+' => function () use ($dpTmp) { @unlink($dpTmp); return fopen($dpTmp, 'x+'); },
    'c+' => fn() => fopen($dpTmp, 'c+'),
];
foreach ($dpOpeners as $dpLabel => $dpOpen) {
    $dpH = $dpOpen();
    ftruncate($dpH, 0);
    fwrite($dpH, 'plain ');
    stream_filter_append($dpH, 'string.toupper');
    fwrite($dpH, 'written');
    rewind($dpH);
    echo str_pad($dpLabel, 13), stream_get_meta_data($dpH)['mode'], ' ', var_export(stream_get_contents($dpH), true), "\n";
    fclose($dpH);
}
@unlink($dpTmp);
?>
--EXPECT--
php://memory w+b 'PLAIN WRITTEN'
php://temp   w+b 'PLAIN WRITTEN'
w+           w+ 'PLAIN WRITTEN'
x+           x+ 'PLAIN WRITTEN'
c+           c+ 'PLAIN WRITTEN'
