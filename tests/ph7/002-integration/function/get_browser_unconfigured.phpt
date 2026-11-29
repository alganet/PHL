--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_browser() answers php's unconfigured warning and false, with the browscap directive
--DESCRIPTION--
With no browscap file configured -- php's default -- get_browser() warns
"browscap ini directive not set" and answers false, after screening its
arguments like any call. The `browscap` directive is Core's, system-only and
unset. Here the function was undefined and the directive unknown.
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
var_dump(function_exists('get_browser'), is_callable('get_browser'));
var_dump(get_browser());
var_dump(get_browser(null, true));
var_dump(get_browser('Mozilla/5.0', false));
var_dump(@get_browser('x'));
var_dump(ini_get('browscap'), ini_set('browscap', '/x'), ini_get('browscap'));
$a = ini_get_all(null, false); var_dump(array_key_exists('browscap', $a), $a['browscap']);
$d = ini_get_all(null, true); var_dump($d['browscap']);
var_dump(array_key_exists('browscap', ini_get_all('core', false)));
echo new ReflectionFunction('get_browser'), "\n";
try { get_browser([]); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { get_browser('a', 'b', 'c'); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$f = get_extension_funcs('standard'); $i = array_search('get_browser', $f);
// (php declares sys_getloadavg() only where getloadavg() exists: not on Windows)
var_dump($f[$i - 1] === (function_exists('sys_getloadavg') ? 'sys_getloadavg' : 'parse_ini_string'), $f[$i + 1]);
var_dump((new ReflectionFunction('get_browser'))->getExtensionName());
$k = array_keys((new ReflectionExtension('Core'))->getINIEntries()); var_dump(in_array('browscap', $k));

--EXPECTF--
bool(true)
bool(true)

Warning: get_browser(): browscap ini directive not set in %s on line 3
bool(false)

Warning: get_browser(): browscap ini directive not set in %s on line 4
bool(false)

Warning: get_browser(): browscap ini directive not set in %s on line 5
bool(false)
bool(false)
string(0) ""
bool(false)
string(0) ""
bool(true)
NULL
array(3) {
  ["global_value"]=>
  NULL
  ["local_value"]=>
  NULL
  ["access"]=>
  int(4)
}
bool(true)
Function [ <internal:standard> function get_browser ] {

  - Parameters [2] {
    Parameter #0 [ <optional> ?string $user_agent = null ]
    Parameter #1 [ <optional> bool $return_array = false ]
  }
  - Return [ object|array|false ]
}

TypeError: get_browser(): Argument #1 ($user_agent) must be of type ?string, array given
ArgumentCountError: get_browser() expects at most 2 arguments, 3 given
bool(true)
string(5) "crc32"
string(8) "standard"
bool(true)
