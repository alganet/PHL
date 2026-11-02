--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk() binds an exception's file and line slots by reference like any other property
--FILE--
<?php
$e = new Exception("m");
array_walk($e, function (&$v, $k) {
    echo json_encode($k), " ", gettype($v), "\n";
    if ($k === "\0*\0message") $v = "changed";
    if ($k === "\0*\0line") $v = 42;
    if ($k === "\0*\0file") $v = "elsewhere.php";
});
var_dump($e->getMessage(), $e->getLine(), $e->getFile());

$err = new TypeError("t");
array_walk($err, function (&$v, $k) {
    if ($k === "\0Error\0previous") $v = new LogicException("prev");
});
var_dump(get_class($err->getPrevious()), $err->getPrevious()->getMessage());
var_dump(array_key_exists('e', $GLOBALS), $GLOBALS['e'] === $e);
--EXPECT--
"\u0000*\u0000message" string
"\u0000Exception\u0000string" string
"\u0000*\u0000code" integer
"\u0000*\u0000file" string
"\u0000*\u0000line" integer
"\u0000Exception\u0000trace" array
"\u0000Exception\u0000previous" NULL
string(7) "changed"
int(42)
string(13) "elsewhere.php"
string(14) "LogicException"
string(4) "prev"
bool(true)
bool(true)
