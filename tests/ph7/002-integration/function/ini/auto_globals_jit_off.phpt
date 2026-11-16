--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
auto_globals_jit=0 builds every superglobal as the request starts, in php's order
--DESCRIPTION--
With auto_globals_jit on (php's default) $_ENV and $_REQUEST join $GLOBALS only
once compiled code names them. Off, php builds all of them as the request
starts, in its registration order -- _GET, _POST, _COOKIE, _SERVER, _ENV,
_REQUEST, _FILES -- after the CLI's argv and argc, and a session.auto_start
session's _SESSION after those. The directive was unknown here, and the
just-in-time view was the only one.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-jit-' . getmypid() . '.php';
file_put_contents($f, <<<'PHP'
<?php
$k = '_ENV';
echo var_export(ini_get('auto_globals_jit'), true), ' ', implode(' ', array_keys($GLOBALS)), ' env=',
    var_export(array_key_exists($k, $GLOBALS), true), "\n";
PHP);
foreach (['', '-d auto_globals_jit=0', '-d auto_globals_jit=0 -d variables_order=GPCS',
    '-d auto_globals_jit=0 -d session.auto_start=1 -d session.save_path=' . escapeshellarg(sys_get_temp_dir())] as $opts) {
    echo "== ", $opts === '' ? '(default)' : preg_replace('~ -d session\.save_path=\S+~', '', $opts), "\n";
    passthru(escapeshellarg(PHP_BINARY) . " -n $opts " . escapeshellarg($f));
}
unlink($f);
?>
--EXPECT--
== (default)
'1' argv argc _GET _POST _COOKIE _FILES _SERVER k env=false
== -d auto_globals_jit=0
'0' argv argc _GET _POST _COOKIE _SERVER _ENV _REQUEST _FILES k env=true
== -d auto_globals_jit=0 -d variables_order=GPCS
'0' argv argc _GET _POST _COOKIE _SERVER _ENV _REQUEST _FILES k env=true
== -d auto_globals_jit=0 -d session.auto_start=1
'0' argv argc _GET _POST _COOKIE _SERVER _ENV _REQUEST _FILES _SESSION k env=true