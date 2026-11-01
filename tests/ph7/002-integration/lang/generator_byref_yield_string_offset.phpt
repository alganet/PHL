--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference generator refuses to yield a string offset
--FILE--
<?php
function &gen() {
    $str = "foo";
    yield $str[0];
}
try {
    foreach (gen() as $v) {}
} catch (Error $e) {
    echo "outside: ", $e->getMessage(), "\n";
}
function &guarded() {
    $str = "foo";
    try {
        yield $str[1];
    } catch (Error $e) {
        echo "inside: ", $e->getMessage(), "\n";
    }
    yield $str;
}
foreach (guarded() as $v) {
    var_dump($v);
}
function &keyed() {
    $str = "foo";
    yield 'k' => $str[2];
}
try {
    foreach (keyed() as $k => $v) {}
} catch (Error $e) {
    echo "keyed: ", $e->getMessage(), "\n";
}
--EXPECT--
outside: Cannot create references to/from string offsets
inside: Cannot create references to/from string offsets
string(3) "foo"
keyed: Cannot create references to/from string offsets
