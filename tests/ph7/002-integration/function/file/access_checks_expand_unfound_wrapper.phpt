--TEST--
file_exists() and the is_* access checks expand a name whose wrapper php did not find, as the open does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip POSIX path expansion');
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl_access_expand_' . getmypid();
@mkdir($dir);
chdir($dir);
file_put_contents('real.txt', 'data');
@mkdir('realdir');
foreach (['zz://../real.txt', 'zz://../realdir', 'zz://a/../../real.txt', 'Z9+.-://../real.txt',
          'zz://real.txt', 'file://../real.txt', '_z://../real.txt', 'zz:/../real.txt', 'nope/../real.txt'] as $p) {
    echo str_pad($p, 24), json_encode([@file_exists($p), @is_readable($p), @is_writable($p),
        @is_executable($p), @is_file($p), @filesize($p)]), "\n";
}
var_dump(file_get_contents('zz://../real.txt'));
unlink('real.txt');
rmdir('realdir');
chdir('/');
rmdir($dir);
--EXPECTF--
zz://../real.txt        [true,true,true,false,false,false]
zz://../realdir         [true,true,true,true,false,false]
zz://a/../../real.txt   [true,true,true,false,false,false]
Z9+.-://../real.txt     [true,true,true,false,false,false]
zz://real.txt           [false,false,false,false,false,false]
file://../real.txt      [false,false,false,false,false,false]
_z://../real.txt        [false,false,false,false,false,false]
zz:/../real.txt         [false,false,false,false,false,false]
nope/../real.txt        [false,false,false,false,false,false]

Warning: file_get_contents(): Unable to find the wrapper "zz" - did you forget to enable it when you configured PHP? in %s on line 12
string(4) "data"
