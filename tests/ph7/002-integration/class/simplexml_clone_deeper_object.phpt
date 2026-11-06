--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Cloning a deeper SimpleXML object copies the node it stands on, keeping its question
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<r><a><b>one</b><b>two</b><c k="v">see</c></a></r>');

// a deeper object keeps its question over a copy of its node
$bs = clone $x->a->b;
var_dump(count($bs), (string) $bs, (string) $bs[1]);
$c = clone $x->a->c;
var_dump((string) $c, (string) $c['k']);

// the copy is not in the tree: writing through it leaves the original alone
$bs[0] = 'changed';
$c['k'] = 'w';
var_dump((string) $bs, (string) $x->a->b, (string) $x->a->c['k']);

// the root's clone is a whole new document
$root = clone $x;
$root->a->c = 'root copy';
echo $root->asXML(), $x->asXML();
?>
--EXPECT--
int(2)
string(3) "one"
string(3) "two"
string(3) "see"
string(1) "v"
string(7) "changed"
string(3) "one"
string(1) "v"
<?xml version="1.0"?>
<r><a><b>one</b><b>two</b><c k="v">root copy</c></a></r>
<?xml version="1.0"?>
<r><a><b>one</b><b>two</b><c k="v">see</c></a></r>
