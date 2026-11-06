--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A gz stream is at its end once its last byte has been read
--FILE--
<?php
// A gz stream reaches its end as soon as the last byte has been read: libz's
// gzeof() is already true then, unlike a plain file's feof(), which waits for
// a read that comes back empty. So the usual loop never sees a false line.
$dir = sys_get_temp_dir() . '/phl_gzeof_' . getmypid();
@mkdir($dir);
$lines = '';
for ($i = 0; $i < 3000; $i++) {
    $lines .= "row $i\n";
}
$files = [
    'many.gz' => gzencode($lines),
    'members.gz' => gzencode("first\n") . gzencode("second\n"),
    'plain.txt' => "not\ncompressed\n",
];
foreach ($files as $name => $bytes) {
    file_put_contents("$dir/$name", $bytes);
    $h = gzopen("$dir/$name", 'r');
    $read = 0;
    $falses = 0;
    while (!gzeof($h)) {
        $line = gzgets($h);
        $line === false ? $falses++ : $read++;
    }
    echo "$name: $read lines, $falses false, gzeof ", var_export(gzeof($h), true), "\n";
    gzclose($h);
    $h = fopen("compress.zlib://$dir/$name", 'r');
    while (($chunk = fread($h, 4096)) !== '' && !feof($h)) {
    }
    echo "  feof after the last chunk: ", var_export(feof($h), true), "\n";
    fclose($h);
    unlink("$dir/$name");
}
rmdir($dir);
--EXPECT--
many.gz: 3000 lines, 0 false, gzeof true
  feof after the last chunk: true
members.gz: 2 lines, 0 false, gzeof true
  feof after the last chunk: true
plain.txt: 2 lines, 0 false, gzeof true
  feof after the last chunk: true
