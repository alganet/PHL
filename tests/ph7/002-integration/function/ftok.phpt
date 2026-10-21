--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ftok() packs a one-byte project id over the file's identity, and says when it cannot stat the path
--FILE--
<?php
// The key packs the project byte into the top 8 bits, so moving the byte by
// one moves the key by 1 << 24, and a byte of 128 or more makes it negative
// (key_t is a signed 32-bit int). The rest is the device and inode on POSIX.
set_error_handler(function ($no, $msg) {
    if (!(error_reporting() & $no)) return true;
    echo "W: $msg\n";
    return true;
});
$f = __FILE__;
$posix = PHP_OS_FAMILY !== 'Windows';
$st = stat($f);
$cases = [
    'project byte steps'  => fn() => ftok($f, 'b') - ftok($f, 'a') === 1 << 24,
    'high byte negative'  => fn() => ftok($f, "\xC8") < 0,
    'C library formula'   => fn() => !$posix || ftok($f, 'a') === (ord('a') << 24 | ($st['dev'] & 0xff) << 16 | ($st['ino'] & 0xffff)),
    'nul project byte'    => fn() => ftok($f, "\0") === ftok($f, 'a') - (ord('a') << 24),
    'int project id'      => fn() => ftok($f, 7) === ftok($f, '7'),
    'directory'           => fn() => !$posix || ftok('/', 'a') !== -1,
    'missing file'        => fn() => ftok('/phl_no_such_file', 'a'),
    'file:// is a path'   => fn() => @ftok("file://$f", 'a'),
    'empty name'          => fn() => ftok('', 'a'),
    'two-byte project'    => fn() => ftok($f, 'ab'),
    'empty project'       => fn() => ftok($f, ''),
    'nul in name'         => fn() => ftok("a\0b", 'a'),
];
foreach ($cases as $name => $c) {
    echo $name, ': ';
    try { echo var_export($c(), true), "\n"; } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
echo new ReflectionFunction('ftok');
--EXPECT--
project byte steps: true
high byte negative: true
C library formula: true
nul project byte: true
int project id: true
directory: true
missing file: W: ftok(): ftok() failed - No such file or directory
-1
file:// is a path: -1
empty name: ValueError: ftok(): Argument #1 ($filename) must not be empty
two-byte project: ValueError: ftok(): Argument #2 ($project_id) must be a single character
empty project: ValueError: ftok(): Argument #2 ($project_id) must be a single character
nul in name: ValueError: ftok(): Argument #1 ($filename) must not contain any null bytes
Function [ <internal:standard> function ftok ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $filename ]
    Parameter #1 [ <required> string $project_id ]
  }
  - Return [ int ]
}
