--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\WhatWg\Url resolves relative references against a base
--FILE--
<?php
use Uri\WhatWg\Url;

$base = new Url("http://a/b/c/d;p?q");
foreach (['g:h', 'g', './g', 'g/', '/g', '//g', '?y', 'g?y', '#s', 'g#s', ';x', '', '.', '..', '../g',
          '../../../../g', '/./g', 'g.', '..g', 'g;x=1/../y', 'http:g', '\\\\x', '//x:1', 'file:x'] as $ref) {
    echo $ref === '' ? "''" : $ref, " => ", Url::parse($ref, $base)->toAsciiString(), "\n";
}
$file = new Url("file:///C:/a/b");
foreach (['x', '/x', '//h/x', '../../..', 'D:/y'] as $ref) {
    echo $ref, " => ", $file->resolve($ref)->toAsciiString(), "\n";
}
$opaque = new Url("foo:op?q");
var_dump(Url::parse("#f", $opaque)->toAsciiString(), Url::parse("x", $opaque));
--EXPECT--
g:h => g:h
g => http://a/b/c/g
./g => http://a/b/c/g
g/ => http://a/b/c/g/
/g => http://a/g
//g => http://g/
?y => http://a/b/c/d;p?y
g?y => http://a/b/c/g?y
#s => http://a/b/c/d;p?q#s
g#s => http://a/b/c/g#s
;x => http://a/b/c/;x
'' => http://a/b/c/d;p?q
. => http://a/b/c/
.. => http://a/b/
../g => http://a/b/g
../../../../g => http://a/g
/./g => http://a/g
g. => http://a/b/c/g.
..g => http://a/b/c/..g
g;x=1/../y => http://a/b/c/y
http:g => http://a/b/c/g
\\x => http://x/
//x:1 => http://x:1/
file:x => file:///x
x => file:///C:/a/x
/x => file:///C:/x
//h/x => file://h/x
../../.. => file:///C:/
D:/y => d:/y
string(10) "foo:op?q#f"
NULL
