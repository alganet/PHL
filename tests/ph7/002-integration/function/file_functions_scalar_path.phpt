--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
File functions convert a bool, int or float path to a string as php's string parameter does
--FILE--
<?php
$cases = [
    'fopen' => fn($p) => fopen($p, 'r'), 'file_get_contents' => fn($p) => file_get_contents($p),
    'file' => fn($p) => file($p), 'readfile' => fn($p) => readfile($p),
    'file_put_contents' => fn($p) => file_put_contents($p, 'x'), 'copy' => fn($p) => copy($p, $p),
    'md5_file' => fn($p) => md5_file($p), 'sha1_file' => fn($p) => sha1_file($p),
    'parse_ini_file' => fn($p) => parse_ini_file($p),
];
foreach ($cases as $k => $f) {
    try { var_dump($f(false)); } catch (Throwable $e) { echo "$k(false): ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
// a number names the file it spells
$dir = sys_get_temp_dir() . '/phl_path_' . getmypid();
mkdir($dir); chdir($dir);
file_put_contents(42, "content\n");
var_dump(file_get_contents(42), file(42), md5_file(42) === md5("content\n"), copy(42, 43), filesize('43'));
unlink('42'); unlink('43'); chdir('/'); rmdir($dir);

--EXPECT--
fopen(false): ValueError: Path must not be empty
file_get_contents(false): ValueError: Path must not be empty
file(false): ValueError: Path must not be empty
readfile(false): ValueError: Path must not be empty
file_put_contents(false): ValueError: Path must not be empty
copy(false): ValueError: Path must not be empty
md5_file(false): ValueError: Path must not be empty
sha1_file(false): ValueError: Path must not be empty
parse_ini_file(false): ValueError: parse_ini_file(): Argument #1 ($filename) must not be empty
string(8) "content
"
array(1) {
  [0]=>
  string(8) "content
"
}
bool(true)
bool(true)
int(8)
