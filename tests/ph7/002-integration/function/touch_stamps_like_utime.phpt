--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
touch() creates a missing file, then stamps it as utime() does, and says which of the two failed
--SKIPIF--
<?php
/* Needs a directory root owns that everyone may write (/tmp), a file root owns
   that nobody else may write (/etc/passwd), and a caller that is not root. */
if (PHP_OS_FAMILY === "Windows" || !function_exists('posix_geteuid') || posix_geteuid() === 0
    || @fileowner('/tmp') !== 0 || !is_writable('/tmp') || @fileowner('/etc/passwd') !== 0) {
    echo "skip needs a non-root POSIX host with a shared /tmp";
}
?>
--FILE--
<?php
// touch() checks the file exists, creates it if not, then stamps it. With no
// time it stamps "now" the way utime(path, NULL) does, which a writable path
// someone else owns accepts; an explicit time needs ownership. A failed stamp
// reads "Utime failed:", a failed create "Unable to create file".
set_error_handler(function ($no, $msg) {
    if (!(error_reporting() & $no)) return true;
    echo "W: $msg\n";
    return true;
});
$cases = [
    'shared dir, now'       => fn() => touch('/tmp'),
    'shared dir, null null' => fn() => touch('/tmp', null, null),
    'shared dir, stamp'     => fn() => touch('/tmp', 1800000000),
    'read-only file, now'   => fn() => touch('/etc/passwd'),
    'read-only file, stamp' => fn() => touch('/etc/passwd', 1800000000, 1800000000),
    'root dir, now'         => fn() => touch('/'),
    'cannot create'         => fn() => touch('/etc/phl_no_such_file'),
    'no parent'             => fn() => touch('/phl_no_such_dir/f'),
    'url shared dir, now'   => fn() => touch('file:///tmp'),
    'url shared dir, stamp' => fn() => touch('file:///tmp', 1800000000),
    'url read-only file'    => fn() => touch('file:///etc/passwd'),
    'url no parent'         => fn() => touch('file:///phl_no_such_dir/f'),
];
foreach ($cases as $name => $f) {
    echo $name, ': ';
    try { echo var_export($f(), true), "\n"; } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
--EXPECT--
shared dir, now: true
shared dir, null null: true
shared dir, stamp: W: touch(): Utime failed: Operation not permitted
false
read-only file, now: W: touch(): Utime failed: Permission denied
false
read-only file, stamp: W: touch(): Utime failed: Operation not permitted
false
root dir, now: W: touch(): Utime failed: Permission denied
false
cannot create: W: touch(): Unable to create file /etc/phl_no_such_file because Permission denied
false
no parent: W: touch(): Unable to create file /phl_no_such_dir/f because No such file or directory
false
url shared dir, now: true
url shared dir, stamp: W: touch(/tmp): Operation failed: Operation not permitted
false
url read-only file: W: touch(/etc/passwd): Operation failed: Permission denied
false
url no parent: W: touch(/phl_no_such_dir/f): Unable to create file /phl_no_such_dir/f because No such file or directory
false
