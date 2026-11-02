--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Throwable::__toString() keeps what it built in the private string property
--FILE--
<?php
class MyEx extends RuntimeException {}
function strip($s) { return preg_replace('~ in [^ ]*:\d+~', ' in F:L', $s); }
$inner = new LogicException("inner");
$outer = new MyEx("outer", 3, $inner);
$a = (array) $outer;
var_dump(strip($a["\0Exception\0string"]));
$s = (string) $outer;
$a = (array) $outer;
var_dump(strip($a["\0Exception\0string"]));
$a = (array) $inner;
var_dump(strip($a["\0Exception\0string"]));
$e = new Error("err");
echo strlen($e->__toString()) > 0 ? "rendered\n" : "";
$a = (array) $e;
var_dump(strip($a["\0Error\0string"]));
var_dump(strpos(serialize($e), 's:13:"' . "\0Error\0string" . '";s:0:') === false);
$r = new ReflectionProperty(Exception::class, 'string');
var_dump(strip($r->getValue($outer)));
--EXPECT--
string(0) ""
string(99) "LogicException: inner in F:L
Stack trace:
#0 {main}

Next MyEx: outer in F:L
Stack trace:
#0 {main}"
string(0) ""
rendered
string(40) "Error: err in F:L
Stack trace:
#0 {main}"
bool(true)
string(99) "LogicException: inner in F:L
Stack trace:
#0 {main}

Next MyEx: outer in F:L
Stack trace:
#0 {main}"
