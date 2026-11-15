--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
CLI: a -d name php does not know is configuration, not a directive
--DESCRIPTION--
php keeps every -d (and php.ini) entry as configuration, but only a name
it knows becomes a directive: an unknown one answers false to ini_get(),
is refused by ini_set() and is absent from ini_get_all(). get_cfg_var()
reads the configuration alone -- any name, the last entry winning, as
written -- and answers false for a directive nothing configured, its
default included, whatever ini_set() later did.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the cases are run through a POSIX shell"; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE');
$bin = realpath($bin) ?: $bin;
$dir = sys_get_temp_dir() . '/phl_dashd_' . getmypid();
mkdir($dir);
file_put_contents("$dir/g.php", <<<'PHP'
<?php
var_dump(ini_get('x'), ini_get('foo.bar'), ini_set('x', '3'), array_key_exists('x', ini_get_all(null, false)));
var_dump(get_cfg_var('x'), get_cfg_var('foo.bar'), get_cfg_var('precision'), get_cfg_var('serialize_precision'), get_cfg_var('nope'));
ini_set('precision', '9');
var_dump(get_cfg_var('precision'), ini_get('precision'));
PHP);
file_put_contents("$dir/t.ini", "x=1\nprecision=7\n");
foreach (['-n -d x=1 -d foo.bar=2 -d precision=5 -d precision=6', '-c t.ini -d x=9'] as $args) {
    exec('cd "' . $dir . '" && "' . $bin . '" ' . $args . ' g.php 2>&1', $out, $rc);
    echo "\$ $args [$rc]\n", implode("\n", $out), "\n";
    $out = [];
}
unlink("$dir/g.php");
unlink("$dir/t.ini");
rmdir($dir);
?>
--EXPECT--
$ -n -d x=1 -d foo.bar=2 -d precision=5 -d precision=6 [0]
bool(false)
bool(false)
bool(false)
bool(false)
string(1) "1"
string(1) "2"
string(1) "6"
bool(false)
bool(false)
string(1) "6"
string(1) "9"
$ -c t.ini -d x=9 [0]
bool(false)
bool(false)
bool(false)
bool(false)
string(1) "9"
bool(false)
string(1) "7"
bool(false)
bool(false)
string(1) "7"
string(1) "9"