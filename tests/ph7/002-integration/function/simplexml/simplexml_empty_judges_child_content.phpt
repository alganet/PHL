--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
empty() on a SimpleXML child judges the child's content, not the object
--SKIPIF--
<?php if (!extension_loaded('simplexml')) echo 'skip simplexml extension not available';
--FILE--
<?php
$sx = simplexml_load_string('<r><c>x</c><z>0</z><s> </s><e/><f b="1"/><g><h/></g><t></t><m>0<q/></m></r>');
foreach (['c', 'z', 's', 'e', 'f', 'g', 't', 'm', 'nope'] as $n) {
    echo $n, ": ", empty($sx->$n) ? "empty" : "not empty", "\n";
}
--EXPECT--
c: not empty
z: empty
s: not empty
e: empty
f: empty
g: not empty
t: empty
m: not empty
nope: empty
