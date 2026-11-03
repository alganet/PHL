--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fscanf(): a read that fails on a write-only handle is reported like fgets()'s
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') { echo "skip the read failure is EBADF's notice, worded per platform"; } ?>
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's fscanf() reads its line through the same reader fgets() uses, and a
 * read that fails -- EBADF on a handle opened only for writing -- raises that
 * reader's notice before the false comes back. This engine answered false in
 * silence. */
$fwoFile = tempnam(sys_get_temp_dir(), 'fwo');
file_put_contents($fwoFile, "1 2\n");
foreach (['w', 'a'] as $fwoMode) {
    $fwoH = fopen($fwoFile, $fwoMode);
    var_dump(fscanf($fwoH, "%d %d"));
    var_dump(fgets($fwoH));
    fclose($fwoH);
}
unlink($fwoFile);
?>
--EXPECTF--

Notice: fscanf(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 10
bool(false)

Notice: fgets(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 11
bool(false)

Notice: fscanf(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 10
bool(false)

Notice: fgets(): Read of 8192 bytes failed with errno=9 Bad file descriptor in %s on line 11
bool(false)
