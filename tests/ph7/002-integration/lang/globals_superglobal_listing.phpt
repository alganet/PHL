--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
$GLOBALS and a top-level get_defined_vars() list php's superglobals in php's order
--DESCRIPTION--
php's symbol table holds argv and argc, then _GET, _POST, _COOKIE, _FILES
and _SERVER. _ENV and _REQUEST join it when compiled code first names them
(a function body counts, and so does eval'd code), and _SESSION each time a
session starts. The others stay reachable by name but are not listed.
--FILE--
<?php
ini_set('session.save_path', sys_get_temp_dir());
ini_set('session.use_cookies', '0');
ini_set('session.cache_limiter', '');
ob_start();
echo implode(",", array_keys($GLOBALS)), "\n";
session_start();
echo implode(",", array_keys(get_defined_vars())), "\n";
var_dump(isset($GLOBALS['_HEADER']), $GLOBALS['_COOKIE'] === $_COOKIE);
eval('$r = $_ENV;');
echo implode(",", array_keys($GLOBALS)), "\n";
session_write_close();
session_start();
echo implode(",", array_keys(get_defined_vars())), "\n";
session_destroy();
ob_end_flush();
function f() { return $_REQUEST; }
--EXPECT--
argv,argc,_GET,_POST,_COOKIE,_FILES,_SERVER,_REQUEST
argv,argc,_GET,_POST,_COOKIE,_FILES,_SERVER,_REQUEST,_SESSION
bool(false)
bool(true)
argv,argc,_GET,_POST,_COOKIE,_FILES,_SERVER,_REQUEST,_SESSION,_ENV,r
argv,argc,_GET,_POST,_COOKIE,_FILES,_SERVER,_REQUEST,_ENV,r,_SESSION
