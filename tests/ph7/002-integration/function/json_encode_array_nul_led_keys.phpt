--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_encode keeps an array's NUL-led keys
--FILE--
<?php
// json_encode() emits an ARRAY's string keys as they are, a NUL-led one
// included -- only an object's mangled non-public property names are left
// out, and an (array) cast of an object shows them.
echo json_encode([0, "\0ab" => 1, "\0null-prefixed value"]), "\n";
echo json_encode(["\0" => 1, "a\0" => 2, "\0*\0p" => 3]), "\n";
$b = [];
$b["\0ab"] = 1;
echo json_encode($b), "\n";
echo json_encode([[ "\0x" => [ "\0y" => 1 ]]]), "\n";
class Thing { public $pub = 1; protected $prot = 2; private $priv = 3; }
echo json_encode(new Thing), "\n";
echo json_encode((array) new Thing), "\n";
class When extends DateTimeImmutable { protected $p = 1; public $q = 2; }
echo json_encode(new When('2020-01-01 00:00', new DateTimeZone('UTC'))), "\n";
echo json_encode(["\0k" => 1], JSON_PRETTY_PRINT), "\n";
--EXPECT--
{"0":0,"\u0000ab":1,"1":"\u0000null-prefixed value"}
{"\u0000":1,"a\u0000":2,"\u0000*\u0000p":3}
{"\u0000ab":1}
[{"\u0000x":{"\u0000y":1}}]
{"pub":1}
{"pub":1,"\u0000*\u0000prot":2,"\u0000Thing\u0000priv":3}
{"q":2,"date":"2020-01-01 00:00:00.000000","timezone_type":3,"timezone":"UTC"}
{
    "\u0000k": 1
}
