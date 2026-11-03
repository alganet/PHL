--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A device read that fails under a read filter is reported like an unfiltered one
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') { echo "skip the read failure is EBADF's notice, worded per platform"; } ?>
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's plain-file read op raises its notice itself, whatever filters sit on
 * the stream: a read filter on a handle opened only for writing changes
 * nothing about the "Read of 8192 bytes failed" the reader reports. */
$file = tempnam(sys_get_temp_dir(), 'frf');
file_put_contents($file, "abc\n");
$readers = [
    'fread' => fn($h) => fread($h, 5),
    'fgets' => fn($h) => fgets($h),
    'stream_get_contents' => fn($h) => stream_get_contents($h),
    'fpassthru' => fn($h) => fpassthru($h),
];
foreach ($readers as $name => $read) {
    $h = fopen($file, 'a');
    stream_filter_append($h, 'string.rot13', STREAM_FILTER_READ);
    echo "$name: ";
    var_dump($read($h));
    fclose($h);
}
unlink($file);
--EXPECTF--
fread: 
Notice: fread(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 8
bool(false)
fgets: 
Notice: fgets(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 9
bool(false)
stream_get_contents: 
Notice: stream_get_contents(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 10
string(0) ""
fpassthru: 
Notice: fpassthru(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 11
int(-1)
