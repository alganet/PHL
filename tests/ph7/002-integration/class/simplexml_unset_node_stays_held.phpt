--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SimpleXML node or attribute unset from its document stays readable through a held object
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<r><a k="kay" j="jay">one</a><b>keep</b><b>also</b></r>');

$b = $x->b[0];
$k = $x->a['k'];
$attrs = $x->a->attributes();
$j = $attrs['j'];

unset($x->b);          // every <b>, through a property
unset($x->a['k']);     // an attribute, through an offset
unset($attrs->j);      // an attribute, through an attribute list
echo $x->asXML();

var_dump((string) $b, $b->getName(), (string) $k, (string) $j);

// the held element can still be written
$b[0] = 'changed';
$b->addChild('kid', 'new');
echo $b->asXML(), "\n";
?>
--EXPECT--
<?xml version="1.0"?>
<r><a>one</a></r>
string(4) "keep"
string(1) "b"
string(3) "kay"
string(3) "jay"
<b>changed<kid>new</kid></b>
