--TEST--
A string repeated past what memory allows stops the script cleanly
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
memory_limit=128M
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
echo str_repeat("ab", 3), "\n";
$s = str_repeat("x", PHP_INT_MAX);
echo "not reached\n";
?>
--EXPECTF--
ababab

Fatal error: Allowed memory size of 134217728 bytes exhausted (tried to allocate %d bytes) in %s on line %d
%A