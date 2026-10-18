--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows lstat() of a symbolic link describes the link, and filetype() says "link"
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: the POSIX lstat is covered elsewhere\n"); ?>
--FILE--
<?php
// On Windows, lstat() of a symbolic link describes the LINK: S_IFLNK and its own
// size, which filetype() reads "link" from -- for a link to a file or a directory.
$d = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phl_wl_' . getmypid();
@mkdir($d);
$f = $d . DIRECTORY_SEPARATOR . 'f';
$sub = $d . DIRECTORY_SEPARATOR . 'sub';
file_put_contents($f, str_repeat('x', 100));
mkdir($sub);
foreach (['to a file' => $f, 'to a directory' => $sub] as $what => $target) {
    $l = $d . DIRECTORY_SEPARATOR . 'l';
    if (!@symlink($target, $l)) { echo "$what: no symlink privilege\n"; continue; }
    $ls = lstat($l);
    $st = stat($l);
    echo "$what: lstat ", decoct($ls['mode'] & 0170000), ', stat ', decoct($st['mode'] & 0170000),
        ', same size ', var_export($ls['size'] === $st['size'], true), ', filetype ', filetype($l),
        ', is_link ', var_export(is_link($l), true), "\n";
    is_dir($target) ? rmdir($l) : unlink($l);
}
echo "plain file: ", decoct(lstat($f)['mode'] & 0170000), ' ', filetype($f), "\n";
echo "directory: ", decoct(lstat($sub)['mode'] & 0170000), ' ', filetype($sub), "\n";
unlink($f); rmdir($sub); rmdir($d);
--EXPECT--
to a file: lstat 120000, stat 100000, same size false, filetype link, is_link true
to a directory: lstat 120000, stat 40000, same size true, filetype link, is_link true
plain file: 100000 file
directory: 40000 dir
