--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
serialize() holds __serialize() and __sleep() to their answers
--FILE--
<?php
set_error_handler(function ($n, $s) { echo "W[$n]: $s\n"; return true; });
class S2 { public $a = 1; function __sleep() { return 1; } }
var_dump(serialize(new S2));
var_dump(serialize([new S2, 2]));
class S3 { public $a = 1; private $p = 2; function __sleep() { return ["a", "nope", "p", 5]; } }
var_dump(str_replace("\0", "~", serialize(new S3)));
class S4 { function __sleep() { return null; } }
var_dump(serialize(new S4));
class S1 { function __serialize() { return 1; } }
try { serialize(new S1); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
W[2]: serialize(): S2::__sleep() should return an array only containing the names of instance-variables to serialize
string(2) "N;"
W[2]: serialize(): S2::__sleep() should return an array only containing the names of instance-variables to serialize
string(20) "a:2:{i:0;N;i:1;i:2;}"
W[2]: serialize(): "nope" returned as member variable from __sleep() but does not exist
W[2]: serialize(): S3::__sleep() should return an array only containing the names of instance-variables to serialize
W[2]: serialize(): "5" returned as member variable from __sleep() but does not exist
string(41) "O:2:"S3":2:{s:1:"a";i:1;s:5:"~S3~p";i:2;}"
W[2]: serialize(): S4::__sleep() should return an array only containing the names of instance-variables to serialize
string(2) "N;"
S1::__serialize() must return an array
