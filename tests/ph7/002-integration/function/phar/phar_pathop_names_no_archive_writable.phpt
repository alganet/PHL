--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: write-mode path doors over a url naming no archive, phar.readonly off
--DESCRIPTION--
With the directive off, a write-mode url naming no archive is refused by
its NAME: mkdir() and rmdir() insist on being able to create the archive,
which a .tar, a .txt or an existing non-phar file is not, and rename()
calls either end that cannot be created invalid or non-writable -- the
destination too, before the two ends are compared. A name php would create
an executable phar under is not exercised: there php creates it.
--INI--
phar.readonly=0
--FILE--
<?php
$tmp = sys_get_temp_dir() . '/phar_pathop_' . getmypid();
@mkdir($tmp);
$norm = function ($s) use ($tmp) {
    $s = strtr($s, '\\', '/');
    $s = str_replace(strtr($tmp, '\\', '/'), 'T', $s);
    $s = str_replace(basename(__FILE__), "F", $s);
    return str_replace(strtr(__DIR__, '\\', '/'), 'D', $s);
};
set_error_handler(function ($no, $msg) use ($norm) { echo "  warn: ", $norm($msg), "\n"; return true; });
$p = new Phar("$tmp/e.phar");
$p['a.txt'] = 'A';
unset($p);
$urls = ['phar://nosuch/x', 'PHAR://nosuch/x', 'phar://' . __DIR__ . '/nope.tar/x',
         'phar://' . __DIR__ . '/missing.txt/x', 'phar://' . __FILE__ . '/x'];
foreach ($urls as $u) {
    echo '== ', $norm($u), "\n";
    $doors = [
        'mkdir' => fn() => mkdir($u),
        'rmdir' => fn() => rmdir($u),
        'rename' => fn() => rename($u, $u . 'y'),
        'rename into' => fn() => rename("phar://$tmp/e.phar/a.txt", $u),
    ];
    foreach ($doors as $k => $f) {
        echo "$k\n";
        var_dump($f());
    }
}
var_dump(file_get_contents("phar://$tmp/e.phar/a.txt"), file_exists(__DIR__ . '/nope.tar'));
@unlink("$tmp/e.phar");
@rmdir($tmp);
?>
--EXPECT--
== phar://nosuch/x
mkdir
  warn: mkdir(): phar error: cannot create directory "phar://nosuch/x", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "phar://nosuch/x", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://nosuch/x" to "phar://nosuch/xy": invalid or non-writable url "phar://nosuch/x"
bool(false)
rename into
  warn: rename(): phar error: cannot rename "phar://T/e.phar/a.txt" to "phar://nosuch/x": invalid or non-writable url "phar://nosuch/x"
bool(false)
== PHAR://nosuch/x
mkdir
  warn: mkdir(): phar error: cannot create directory "PHAR://nosuch/x", no phar archive specified
bool(false)
rmdir
  warn: rmdir(): phar error: cannot remove directory "PHAR://nosuch/x", no phar archive specified, or phar archive does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "PHAR://nosuch/x" to "PHAR://nosuch/xy": invalid or non-writable url "PHAR://nosuch/x"
bool(false)
rename into
  warn: rename(): phar error: cannot rename "phar://T/e.phar/a.txt" to "PHAR://nosuch/x": invalid or non-writable url "PHAR://nosuch/x"
bool(false)
== phar://D/nope.tar/x
mkdir
  warn: mkdir(): Cannot create phar 'D/nope.tar', file extension (or combination) not recognised or the directory does not exist
bool(false)
rmdir
  warn: rmdir(): Cannot create phar 'D/nope.tar', file extension (or combination) not recognised or the directory does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/nope.tar/x" to "phar://D/nope.tar/xy": invalid or non-writable url "phar://D/nope.tar/x"
bool(false)
rename into
  warn: rename(): phar error: cannot rename "phar://T/e.phar/a.txt" to "phar://D/nope.tar/x": invalid or non-writable url "phar://D/nope.tar/x"
bool(false)
== phar://D/missing.txt/x
mkdir
  warn: mkdir(): Cannot create phar 'D/missing.txt', file extension (or combination) not recognised or the directory does not exist
bool(false)
rmdir
  warn: rmdir(): Cannot create phar 'D/missing.txt', file extension (or combination) not recognised or the directory does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/missing.txt/x" to "phar://D/missing.txt/xy": invalid or non-writable url "phar://D/missing.txt/x"
bool(false)
rename into
  warn: rename(): phar error: cannot rename "phar://T/e.phar/a.txt" to "phar://D/missing.txt/x": invalid or non-writable url "phar://D/missing.txt/x"
bool(false)
== phar://D/F/x
mkdir
  warn: mkdir(): Cannot create phar 'D/F', file extension (or combination) not recognised or the directory does not exist
bool(false)
rmdir
  warn: rmdir(): Cannot create phar 'D/F', file extension (or combination) not recognised or the directory does not exist
bool(false)
rename
  warn: rename(): phar error: cannot rename "phar://D/F/x" to "phar://D/F/xy": invalid or non-writable url "phar://D/F/x"
bool(false)
rename into
  warn: rename(): phar error: cannot rename "phar://T/e.phar/a.txt" to "phar://D/F/x": invalid or non-writable url "phar://D/F/x"
bool(false)
string(1) "A"
bool(false)
