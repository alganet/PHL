--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
tempnam() names its file under the directory's real path, and opens no stream to make it
--DESCRIPTION--
php's tempnam() resolves $directory to its real path before naming anything
in it, so "." comes back absolute and "sub/.." collapses. It creates the file
through a bare descriptor that it closes at once, so the next stream's
resource number is the one it would have had anyway. PHL's tempnam() was PHP
code: it kept the directory as written and created the file with fopen(),
which used up a resource number.
--FILE--
<?php
$base = sys_get_temp_dir() . '/phl_tempnam_' . getmypid();
@mkdir("$base/sub", 0777, true);
$cwd = getcwd();
chdir($base);
foreach (['.', 'sub/..', 'sub', './sub//'] as $d) {
    $t = tempnam($d, 'x');
    echo var_export($d, true), ': ', var_export(dirname($t) === realpath($d), true),
        ' ', var_export(file_exists($t), true), "\n";
    unlink($t);
}
chdir($cwd);
$a = (int)fopen('php://memory', 'r');
$t = tempnam($base, 'z');
echo 'numbers used: ', (int)fopen('php://memory', 'r') - $a - 1, "\n";
unlink($t);
rmdir("$base/sub");
rmdir($base);
?>
--EXPECT--
'.': true true
'sub/..': true true
'sub': true true
'./sub//': true true
numbers used: 0
