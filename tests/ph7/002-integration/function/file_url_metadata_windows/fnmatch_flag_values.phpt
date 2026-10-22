--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows the FNM_* constants are php's BSD values, NOESCAPE 1 and PATHNAME 2
--SKIPIF--
<?php if (PHP_OS_FAMILY !== "Windows") echo "skip Windows only"; ?>
--FILE--
<?php
// Windows php carries its own BSD fnmatch(), whose flag values put NOESCAPE at 1
// and PATHNAME at 2, the reverse of glibc's; each flag below is asked for by
// name and must do its own job.
var_dump(FNM_NOESCAPE, FNM_PATHNAME, FNM_PERIOD, FNM_CASEFOLD);
var_dump(fnmatch('a\\*', 'a\\x', FNM_NOESCAPE));   // a backslash, then any run
var_dump(fnmatch('a\\*', 'a*'));                   // an escaped star
var_dump(fnmatch('*', 'a/b', FNM_PATHNAME));       // a star stops at a slash
var_dump(fnmatch('*', 'a/b'));
var_dump(fnmatch('*', '.hidden', FNM_PERIOD));
var_dump(fnmatch('A*', 'abc', FNM_CASEFOLD));
?>
--EXPECT--
int(1)
int(2)
int(4)
int(16)
bool(true)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
