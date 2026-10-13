--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
and, or and xor end a print or yield operand, and stay inside a throw one
--FILE--
<?php
try { $x = throw new Exception("t") and false; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$r = print 1 ? "x" and 0 : "y"; echo "\n"; var_dump($r);
$r = print ("p" and 0); echo "\n"; var_dump($r);
var_dump(strlen(print "q" and 1));
$r = print "A" AND false; echo "\n"; var_dump($r);
$r = print "B" || false; echo "\n"; var_dump($r);
function g() { $r = yield 'k' => 'v' or 1; var_dump($r); $r = yield (1 and 0); var_dump($r); $r = yield 1 ? 2 and 3 : 4; var_dump($r); }
$g = g(); foreach ($g as $k => $v) { var_dump($k, $v); }
$r = print "a" and false; var_dump($r);
$r = print "b" or true; echo "\n"; var_dump($r);
print "c" xor true; echo "\n";
?>
--EXPECT--
Error: Can only throw objects

int(1)

int(1)
qint(1)
A
int(1)
1
int(1)
string(1) "k"
string(1) "v"
NULL
int(0)
bool(false)
NULL
int(1)
bool(true)
NULL
aint(1)
b
int(1)
c
