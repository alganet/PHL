--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
cli_set_process_title() writes the title over the argument area that /proc/self/cmdline reads, and $argv is untouched
--DESCRIPTION--
php's CLI keeps its process title in the memory the argument strings came in,
padded with NULs, which is what /proc/<pid>/cmdline and ps read back. The
title starts out empty. One as long as the area, or longer, is refused with
"Too long" and the old title stays. The script's $argv and environment are
copies and do not change. Neither function existed here.
--SKIPIF--
<?php if (!is_readable('/proc/self/cmdline')) die("skip needs /proc/self/cmdline (Linux)"); ?>
--ENV--
PTTEST=env-ok
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "W: $msg\n"; return true; });
$cmdline = fn() => rtrim(file_get_contents('/proc/self/cmdline'), "\0");
var_dump(cli_get_process_title());
var_dump(cli_set_process_title('my worker'), cli_get_process_title(), $cmdline());
var_dump(cli_set_process_title(str_repeat('x', 1 << 20)), cli_get_process_title());
var_dump(cli_set_process_title(''), cli_get_process_title(), $cmdline());
var_dump(count($argv) >= 1 && $argv === $_SERVER['argv'] && is_file($argv[0]), getenv('PTTEST'));
try {
    cli_set_process_title([]);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
string(0) ""
bool(true)
string(9) "my worker"
string(9) "my worker"
W: cli_set_process_title(): cli_set_process_title had an error: Too long
bool(false)
string(9) "my worker"
bool(true)
string(0) ""
string(0) ""
bool(true)
string(6) "env-ok"
cli_set_process_title(): Argument #1 ($title) must be of type string, array given
