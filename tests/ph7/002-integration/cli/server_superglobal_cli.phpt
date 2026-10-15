--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The CLI's $_SERVER is the environment and then php's own keys; variables_order selects
--DESCRIPTION--
php CLI copies the environment into $_SERVER (S in variables_order) and into
$_ENV (E), and then adds PHP_SELF, SCRIPT_NAME, SCRIPT_FILENAME,
PATH_TRANSLATED, DOCUMENT_ROOT, REQUEST_TIME_FLOAT, REQUEST_TIME, argv and argc,
in that order.
--INI--
variables_order=EGPCS
--FILE--
<?php
$env = getenv();
$keys = array_keys($_SERVER);
var_dump(array_slice($keys, 0, count($env)) === array_keys($env));
echo implode(",", array_slice($keys, count($env))), "\n";
var_dump($_ENV === $env);
var_dump(gettype($_SERVER['REQUEST_TIME']), gettype($_SERVER['REQUEST_TIME_FLOAT']),
    $_SERVER['REQUEST_TIME'] === (int)$_SERVER['REQUEST_TIME_FLOAT'],
    $_SERVER['PHP_SELF'] === $_SERVER['SCRIPT_NAME'], $_SERVER['PHP_SELF'] === $_SERVER['SCRIPT_FILENAME'],
    $_SERVER['SCRIPT_FILENAME'] === $_SERVER['PATH_TRANSLATED'], $_SERVER['DOCUMENT_ROOT'],
    $_SERVER['argv'] === $argv, $_SERVER['argc'] === $argc, isset($_SERVER['PWD']) === isset($env['PWD']));
$file = sys_get_temp_dir() . '/phlt-vorder-' . getmypid() . '.php';
file_put_contents($file, '<?php echo count($_ENV) > 0 ? "env" : "no env", ", ", isset($_SERVER["PHP_SELF"]) ? "server" : "no server", "\n";');
foreach (['GPCS', 'EGPC'] as $order) {
    echo $order, ": ";
    passthru(escapeshellarg(PHP_BINARY) . ' -d variables_order=' . $order . ' ' . escapeshellarg($file));
}
unlink($file);
--EXPECT--
bool(true)
PHP_SELF,SCRIPT_NAME,SCRIPT_FILENAME,PATH_TRANSLATED,DOCUMENT_ROOT,REQUEST_TIME_FLOAT,REQUEST_TIME,argv,argc
bool(true)
string(7) "integer"
string(6) "double"
bool(true)
bool(true)
bool(true)
bool(true)
string(0) ""
bool(true)
bool(true)
bool(true)
GPCS: no env, server
EGPC: env, no server
