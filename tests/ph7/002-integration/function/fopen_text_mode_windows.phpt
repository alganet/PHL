--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fopen()'s t mode on Windows translates line ends as php's C runtime does
--DESCRIPTION--
On Windows php opens a `t` file in the C runtime's text mode: each \n written
goes out as \r\n (fwrite() and ftell() count what the script handed over), a
\r\n read comes back as \n and a lone \r stays, a Ctrl-Z ends the read until a
seek, and fseek() offsets are the file's own. `b` wins over `t`. Elsewhere `t`
changes nothing. Expectation taken from php.exe on Windows.
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') echo "skip the C runtime's text mode is Windows'"; ?>
--FILE--
<?php
$f = sys_get_temp_dir() . '/phl_tmode_' . getmypid();
$raw = function () use ($f) { return bin2hex(file_get_contents($f)); };
$h = fopen($f, 'wt'); var_dump(fwrite($h, "a\nb\r\nc\rd\n")); var_dump(ftell($h)); fclose($h); echo "w: ", $raw(), "\n";
$h = fopen($f, 'rt'); var_dump(bin2hex(fread($h, 100))); fclose($h);
$h = fopen($f, 'rt'); var_dump(bin2hex(fread($h, 2)), ftell($h), bin2hex(fread($h, 3)), ftell($h)); fclose($h);
$h = fopen($f, 'rt'); var_dump(bin2hex(fgets($h)), bin2hex(fgets($h)), bin2hex(fgets($h)), feof($h)); fclose($h);
file_put_contents($f, "x\r\ny\x1az\r\n");
$h = fopen($f, 'rt'); var_dump(bin2hex(stream_get_contents($h))); fclose($h);
$h = fopen($f, 'r'); var_dump(bin2hex(stream_get_contents($h))); fclose($h);
$h = fopen($f, 'rb'); var_dump(bin2hex(stream_get_contents($h))); fclose($h);
$h = fopen($f, 'at'); fwrite($h, "q\n"); fclose($h); echo "a: ", $raw(), "\n";
$h = fopen($f, 'w+t'); fwrite($h, "1\n2\n"); rewind($h); var_dump(bin2hex(fread($h, 10)), ftell($h)); fseek($h, 1); var_dump(bin2hex(fread($h, 10))); fclose($h); echo "w+: ", $raw(), "\n";
$h = fopen($f, 'wt'); fwrite($h, str_repeat("\n", 5000)); fclose($h); echo "big: ", strlen(file_get_contents($f)), "\n";
$h = fopen($f, 'rt'); $n = 0; while (!feof($h)) { $n += strlen(fread($h, 8192)); } fclose($h); echo "bigread: $n\n";
file_put_contents($f, "e\r");
$h = fopen($f, 'rt'); var_dump(bin2hex(fread($h, 10))); fclose($h);
var_dump(fstat(fopen($f,'rt'))['size']);
$h = @fopen($f, 'xt'); var_dump($h);
unlink($f);
$h = fopen($f, 'xt'); fwrite($h, "n\n"); fclose($h); echo "x: ", $raw(), "\n"; unlink($f);
$h = fopen($f, 'wt'); fwrite($h, "p\x1aq\n"); fclose($h);
$h = fopen($f, 'rt'); var_dump(bin2hex(fread($h, 10)), feof($h), bin2hex(fread($h, 10))); fseek($h, 2); var_dump(bin2hex(fread($h, 10))); fclose($h);
$h = fopen($f, 'r+t'); fseek($h, 0, SEEK_END); fwrite($h, "z\n"); rewind($h); var_dump(bin2hex(stream_get_contents($h))); fclose($h); echo "r+: ", $raw(), "\n";
var_dump(file_put_contents($f, "k\n"), $raw());
$h = fopen($f, 'rbt'); var_dump(bin2hex(fread($h, 10))); fclose($h);
$h = fopen($f, 'rtb'); var_dump(bin2hex(fread($h, 10))); fclose($h);
unlink($f);
$h = @fopen($f, 'tr'); var_dump($h);
--EXPECT--
int(9)
int(9)
w: 610d0a620d0d0a630d640d0a
string(18) "610a620d0a630d640a"
string(4) "610a"
int(2)
string(6) "620d0a"
int(5)
string(4) "610a"
string(6) "620d0a"
string(8) "630d640a"
bool(false)
string(6) "780a79"
string(16) "780d0a791a7a0d0a"
string(16) "780d0a791a7a0d0a"
a: 780d0a791a7a0d0a710d0a
string(8) "310a320a"
int(4)
string(6) "0a320a"
w+: 310d0a320d0a
big: 10000
bigread: 5000
string(4) "650d"
int(2)
bool(false)
x: 6e0d0a
string(2) "70"
bool(true)
string(0) ""
string(4) "710a"
string(2) "70"
r+: 701a710d0a7a0d0a
int(2)
string(4) "6b0a"
string(4) "6b0a"
string(4) "6b0a"
bool(false)
