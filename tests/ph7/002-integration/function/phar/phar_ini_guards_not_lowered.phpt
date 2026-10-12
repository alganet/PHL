--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: phar.readonly and phar.require_hash cannot be lowered at run time
--DESCRIPTION--
php lets a script RAISE either of phar's two guards with ini_set(), but not
lower one below the value the configuration started with: the call answers
false and the value stays. Started off, a guard can be raised and lowered
again freely.
--INI--
phar.readonly=1
phar.require_hash=1
--FILE--
<?php
foreach (['phar.readonly', 'phar.require_hash'] as $n) {
    echo "$n: ";
    var_dump(ini_set($n, '0'), ini_get($n), ini_set($n, 'off'), ini_set($n, false), ini_set($n, '1'), ini_get($n));
}
$f = sys_get_temp_dir() . '/phlt-pharini-' . getmypid() . '.php';
file_put_contents($f, '<?php foreach (["phar.readonly", "phar.require_hash"] as $n) { var_dump(ini_set($n, "1"), ini_set($n, "0"), ini_get($n)); }');
echo "started off:\n";
passthru(escapeshellarg(PHP_BINARY) . ' -d phar.readonly=0 -d phar.require_hash=0 ' . escapeshellarg($f));
unlink($f);
?>
--EXPECT--
phar.readonly: bool(false)
string(1) "1"
bool(false)
bool(false)
string(1) "1"
string(1) "1"
phar.require_hash: bool(false)
string(1) "1"
bool(false)
bool(false)
string(1) "1"
string(1) "1"
started off:
string(1) "0"
string(1) "1"
string(1) "0"
string(1) "0"
string(1) "1"
string(1) "0"
