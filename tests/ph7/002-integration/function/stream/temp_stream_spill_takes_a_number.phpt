--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php://temp's move to a file takes a resource number
--DESCRIPTION--
php's temp stream moves its content to a temp FILE on the first non-empty
write whose position plus length reaches maxmemory -- once -- and that file
is a stream of its own, so it takes the next resource number and every
resource opened after it is numbered one further on. php://memory never
moves. Here the content stayed in memory and took no number, so the
resources after a large php://temp were numbered one short of php's.
--FILE--
<?php
// php://temp moves its content to a temp FILE on the first write whose position
// plus length reaches maxmemory, and that file takes a resource number of its own
$id = fn() => (int)fopen("php://memory", "r");
$t = fopen("php://temp/maxmemory:0", "w+"); echo "maxmemory 0, opened: ", $id(), "\n";
fwrite($t, ""); echo "an empty write moves nothing: ", $id(), "\n";
fwrite($t, "x"); echo "the first byte does: ", $id(), "\n";
$u = fopen("php://temp/maxmemory:4", "w+"); fwrite($u, "abc"); echo "3 of 4: ", $id(), "\n";
fwrite($u, "d"); echo "4 of 4: ", $id(), "\n";
fwrite($u, "e"); echo "once only: ", $id(), "\n";
$v = fopen("php://temp/maxmemory:4", "w+"); fseek($v, 10); fwrite($v, "z"); echo "the position counts: ", $id(), "\n";
$w = fopen("php://memory", "w+"); fwrite($w, str_repeat("q", 100)); echo "php://memory never: ", $id(), "\n";
$o = new SplTempFileObject(0); $o->fwrite("a"); echo "SplTempFileObject(0): ", $id(), "\n";
$a = fopen("php://temp/maxmemory:4", "a+"); fwrite($a, "hello"); fseek($a, 0); fwrite($a, "X"); rewind($a);
echo "append mode ends at the move: ", stream_get_contents($a), "\n";
--EXPECT--
maxmemory 0, opened: 7
an empty write moves nothing: 8
the first byte does: 10
3 of 4: 13
4 of 4: 15
once only: 16
the position counts: 20
php://memory never: 22
SplTempFileObject(0): 26
append mode ends at the move: Xello
