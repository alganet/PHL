--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fatal_error_backtraces off: a fatal error is reported without its Stack trace block
--DESCRIPTION--
php 8.5 appends a `Stack trace:` block to a fatal error (not to an uncaught
exception, whose trace is its own) while fatal_error_backtraces is on, which is
its default. Off, the report is the sentence and its location alone. The
directive was unknown here and the trace was always written.
--INI--
display_errors=stderr
log_errors=0
--FILE--
<?php
var_dump(ini_get('fatal_error_backtraces'), ini_get_all()['fatal_error_backtraces']['access']);
var_dump(ini_set('fatal_error_backtraces', '0'));
$inc = sys_get_temp_dir() . '/phl_fatal_bt_' . getmypid() . '.php';
file_put_contents($inc, '<?php function g() {}');
register_shutdown_function(function () use ($inc) { unlink($inc); echo "done\n"; });
function g() {}
function load($f) { include $f; }
load($inc);
?>
--EXPECTF--
string(1) "1"
int(7)
string(1) "1"
Fatal error: Cannot redeclare function g() (previously declared in %s:%d) in %s on line 1
done
