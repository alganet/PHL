--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php://memory and php://temp opened for appending write at the end, until php://temp would spill
--FILE--
<?php
foreach (['php://temp', 'php://memory', 'php://temp/maxmemory:4'] as $u) foreach (['w+', 'a+', 'a', 'r+', 'ab+'] as $m) {
    $fp = fopen($u, $m);
    var_dump(fwrite($fp, "hello"), ftell($fp));
    fseek($fp, 1);
    var_dump(fwrite($fp, "world"), ftell($fp));
    var_dump(stream_get_contents($fp, -1, 0), ftell($fp));
    fclose($fp);
}
foreach (['php://temp/maxmemory:4', 'php://temp/maxmemory:0', 'php://temp/maxmemory:100', 'php://temp/maxmemory:5', 'php://temp/maxmemory:6', 'php://temp/maxmemory:x'] as $u) {
    $fp = fopen($u, 'a+'); fwrite($fp, "hello"); fseek($fp, 1); fwrite($fp, "world");
    echo $u, ' ', stream_get_contents($fp, -1, 0), "\n";
}
$fp = fopen('php://temp/maxmemory:8', 'a+'); fwrite($fp, "abc"); fseek($fp, 0); fwrite($fp, "def"); fseek($fp, 0); fwrite($fp, "ghi"); echo stream_get_contents($fp, -1, 0), "\n";
$fp = fopen("php://temp/maxmemory:5", "w+"); fwrite($fp, "abc"); fseek($fp, 0); fwrite($fp, "xyz"); echo stream_get_contents($fp, -1, 0), " ", ftell($fp), "\n"; fseek($fp, 1); fwrite($fp, "Q"); echo stream_get_contents($fp, -1, 0), "\n"; $fp = fopen("php://temp/maxmemory:5", "w+"); fwrite($fp, "abc"); fseek($fp, 0); echo ftell($fp), " "; fwrite($fp, "xy"); echo stream_get_contents($fp, -1, 0), "\n";

--EXPECT--
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(10) "helloworld"
int(10)
int(5)
int(5)
int(5)
int(6)
string(10) "helloworld"
int(10)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(10) "helloworld"
int(10)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(10) "helloworld"
int(10)
int(5)
int(5)
int(5)
int(6)
string(10) "helloworld"
int(10)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(10) "helloworld"
int(10)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
int(5)
int(5)
int(5)
int(6)
string(6) "hworld"
int(6)
php://temp/maxmemory:4 hworld
php://temp/maxmemory:0 hworld
php://temp/maxmemory:100 helloworld
php://temp/maxmemory:5 hworld
php://temp/maxmemory:6 hworld
php://temp/maxmemory:x hworld
abcdefghi
xyz 3
xQz
0 xyc
