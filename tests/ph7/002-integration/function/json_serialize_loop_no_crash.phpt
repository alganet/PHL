--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A jsonSerialize() loop ends in a fatal, not a crash
--FILE--
<?php
// A jsonSerialize() answering a fresh object re-enters the encoder at every hop:
// an unbounded C->PHP->C loop. Both engines must end it with a fatal (exit 255),
// never by running the native stack out (a signal).
$src = [
    'class J implements JsonSerializable { function jsonSerialize(): mixed { return new J; } } json_encode(new J);',
];
$dir = sys_get_temp_dir() . '/phl-jsonrec-' . getmypid();
@mkdir($dir);
foreach ($src as $i => $code) {
    file_put_contents("$dir/t.php", "<?php\n$code\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=0 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    echo "case $i: exit $rc", $rc === 0 ? ' ' . implode('|', $out) : '', "\n";
}
unlink("$dir/t.php");
rmdir($dir);
--EXPECT--
case 0: exit 255
