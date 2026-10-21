--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failed read says so at every reader, naming the size it asked for, and ends the stream
--SKIPIF--
<?php
/* POSIX opens a directory and fails the READ (EISDIR); Windows refuses the open. */
if (PHP_OS_FAMILY === "Windows") echo "skip a directory cannot be opened as a file on Windows";
?>
--FILE--
<?php
// A read that FAILS -- a directory opened as a file -- is php's notice from its
// plain read op at every reader, naming the size that reader asked for, and it
// ends the stream: readfile() answers -1, stream_copy_to_stream() false.
$d = sys_get_temp_dir() . '/phl_read_dir_' . getmypid();
@mkdir($d);
set_error_handler(function ($no, $msg) {
    if (!(error_reporting() & $no)) return true;
    echo "  [$no] ", preg_replace('/Read of \d+ bytes/', 'Read of N bytes', $msg), "\n";
    return true;
});
$size = filesize($d);
$t = function ($label, $f) { echo "$label:\n"; $r = $f(); echo "  => ", is_scalar($r) ? var_export($r, true) : json_encode($r), "\n"; };
$t('file_get_contents names the whole size', function () use ($d, $size) {
    $seen = null;
    set_error_handler(function ($no, $msg) use (&$seen) { $seen = $msg; return true; });
    $r = file_get_contents($d);
    restore_error_handler();
    return [$r, $seen === "file_get_contents(): Read of " . ($size + 8192) . " bytes failed with errno=21 Is a directory"];
});
$t('file_get_contents with a length', fn() => file_get_contents($d, false, null, 0, 10));
$t('file', fn() => file($d));
$t('readfile', fn() => readfile($d));
$t('md5_file', fn() => md5_file($d));
$t('sha1_file', fn() => sha1_file($d));
$t('stream_get_contents', function () use ($d) { $h = fopen($d, 'r'); return stream_get_contents($h); });
$t('feof after a failed read', function () use ($d) { $h = fopen($d, 'r'); fread($h, 1); return feof($h); });
$t('stream_copy_to_stream', function () use ($d) { $h = fopen($d, 'r'); return stream_copy_to_stream($h, fopen('php://memory', 'w')); });
$t('write-only handle stays open', function () use ($d) { $h = fopen("$d/f", 'w'); fread($h, 1); return feof($h); });
@unlink("$d/f");
rmdir($d);
--EXPECT--
file_get_contents names the whole size:
  => ["",true]
file_get_contents with a length:
  [8] file_get_contents(): Read of N bytes failed with errno=21 Is a directory
  => ''
file:
  [8] file(): Read of N bytes failed with errno=21 Is a directory
  => []
readfile:
  [8] readfile(): Read of N bytes failed with errno=21 Is a directory
  => -1
md5_file:
  [8] md5_file(): Read of N bytes failed with errno=21 Is a directory
  => 'd41d8cd98f00b204e9800998ecf8427e'
sha1_file:
  [8] sha1_file(): Read of N bytes failed with errno=21 Is a directory
  => 'da39a3ee5e6b4b0d3255bfef95601890afd80709'
stream_get_contents:
  [8] stream_get_contents(): Read of N bytes failed with errno=21 Is a directory
  => ''
feof after a failed read:
  [8] fread(): Read of N bytes failed with errno=21 Is a directory
  => true
stream_copy_to_stream:
  [8] stream_copy_to_stream(): Read of N bytes failed with errno=21 Is a directory
  => false
write-only handle stays open:
  [8] fread(): Read of N bytes failed with errno=9 Bad file descriptor
  => false
