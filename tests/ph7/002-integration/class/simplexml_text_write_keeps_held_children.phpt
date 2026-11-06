--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SimpleXML text write keeps the element children a script holds (php frees them under the held object, so only PHL's answer is defined)
--EXTENSIONS--
simplexml
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL-pinned: php reads freed memory here";
}
?>
--FILE--
<?php
$x = simplexml_load_string('<r><a>lead<c k="v">deep<d>deeper</d></c>tail</a></r>');
$c = $x->a->c[0];
$k = $x->a->c['k'];
$d = $x->a->c->d[0];

$x->a = 'replaced';
echo $x->asXML();

// what the script held is still there, out of the document
var_dump((string) $c, (string) $k, (string) $d, $c->getName());
echo $c->asXML(), "\n";

// and the same through an offset write and an empty write
$y = simplexml_load_string('<r><a><e>one</e></a><b><f>two</f></b></r>');
$e = $y->a->e[0];
$f = $y->b->f[0];
$y->a[0] = 'by offset';
$y->b = '';
echo $y->asXML();
var_dump((string) $e, (string) $f);
?>
--EXPECT--
<?xml version="1.0"?>
<r><a>replaced</a></r>
string(4) "deep"
string(1) "v"
string(6) "deeper"
string(1) "c"
<c k="v">deep<d>deeper</d></c>
<?xml version="1.0"?>
<r><a>by offset</a><b/></r>
string(3) "one"
string(3) "two"
