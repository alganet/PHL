--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
highlight_file(), show_source() and php_strip_whitespace() refuse a NUL in the filename
--FILE--
<?php foreach (["md5_file" => fn() => md5_file("/tmp\0x"), "highlight_file" => fn() => highlight_file("/tmp\0x"), "show_source" => fn() => show_source("/tmp\0x"), "php_strip_whitespace" => fn() => php_strip_whitespace("/tmp\0x")] as $n => $f) { try { $f(); echo "$n no\n"; } catch (ValueError $e) { echo $e->getMessage(), "\n"; } }
--EXPECT--
md5_file(): Argument #1 ($filename) must not contain any null bytes
highlight_file(): Argument #1 ($filename) must not contain any null bytes
show_source(): Argument #1 ($filename) must not contain any null bytes
php_strip_whitespace(): Argument #1 ($filename) must not contain any null bytes
