--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A save handler is named the way php's module lookup names it
--DESCRIPTION--
php resolves session.save_handler in its module list, ignoring case: `FILES`
is the files store, and `user` (in any case) is refused by name because only
session_set_save_handler() may install it -- ini_set() warns, and
session_module_name() throws a ValueError. A name with no module warns and is
refused. session_module_name() answers the module's own lower-case name.
--INI--
session.use_cookies=0
session.gc_probability=0
--FILE--
<?php
ob_start();
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
var_dump(ini_set('session.save_handler', 'user'), ini_get('session.save_handler'));
var_dump(ini_set('session.save_handler', 'User'));
var_dump(ini_set('session.save_handler', 'bogus'), ini_get('session.save_handler'));
var_dump(ini_set('session.save_handler', 'FILES'), ini_get('session.save_handler'), session_module_name());
try { session_module_name('USER'); } catch (ValueError $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump(session_module_name('nope'), session_module_name('Files'), session_module_name());
class H implements SessionHandlerInterface {
    function open($p, $n): bool { return true; } function close(): bool { return true; }
    function read($i): string { return ''; } function write($i, $d): bool { return true; }
    function destroy($i): bool { return true; } function gc($m): int|false { return 0; }
}
var_dump(session_set_save_handler(new H), ini_get('session.save_handler'), session_module_name());
var_dump(session_module_name('files'), session_module_name());
ob_end_flush();
--EXPECT--
[2] ini_set(): Session save handler "user" cannot be set by ini_set()
bool(false)
string(5) "files"
[2] ini_set(): Session save handler "user" cannot be set by ini_set()
bool(false)
[2] ini_set(): Session save handler "bogus" cannot be found
bool(false)
string(5) "files"
string(5) "files"
string(5) "FILES"
string(5) "files"
ValueError: session_module_name(): Argument #1 ($module) cannot be "user"
[2] session_module_name(): Session handler module "nope" cannot be found
bool(false)
string(5) "files"
string(5) "files"
bool(true)
string(4) "user"
string(4) "user"
string(4) "user"
string(5) "files"
