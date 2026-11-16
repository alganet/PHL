--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
register_argc_argv is a directive, and a command line registers $argv whatever it says
--DESCRIPTION--
php 8.5 declares register_argc_argv with the default "0" (PERDIR|SYSTEM), and its
CLI registers $argv and $argc -- the globals and the $_SERVER pair -- whatever
the directive says. The directive was unknown here: ini_get() answered false and
ini_get_all() had no row for it.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-argc-argv-' . getmypid() . '.php';
file_put_contents($f, <<<'PHP'
<?php
echo var_export(ini_get('register_argc_argv'), true), ' argv=', implode(',', array_slice($argv, 1)), ' argc=', $argc,
    ' server=', implode(',', array_slice($_SERVER['argv'], 1)), ' ', $_SERVER['argc'], "\n";
$row = ini_get_all()['register_argc_argv'] ?? null;
echo json_encode($row), "\n";
PHP);
foreach (['', '-d register_argc_argv=1', '-d register_argc_argv=off'] as $opts) {
    echo "== ", $opts === '' ? '(default)' : $opts, "\n";
    passthru(escapeshellarg(PHP_BINARY) . " -n $opts " . escapeshellarg($f) . ' x y');
}
unlink($f);
?>
--EXPECT--
== (default)
'0' argv=x,y argc=3 server=x,y 3
{"global_value":"0","local_value":"0","access":6}
== -d register_argc_argv=1
'1' argv=x,y argc=3 server=x,y 3
{"global_value":"1","local_value":"1","access":6}
== -d register_argc_argv=off
'' argv=x,y argc=3 server=x,y 3
{"global_value":"","local_value":"","access":6}