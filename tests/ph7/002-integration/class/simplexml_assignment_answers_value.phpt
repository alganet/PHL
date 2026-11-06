--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment through a SimpleXML property or offset answers the value assigned
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<root/>');

// the assignment answers the value assigned, not the text stored
var_dump($x->count = 42);
var_dump($x['ratio'] = 1.5);
var_dump($x->flag = true);
var_dump($x->none = null);
var_dump($x->count .= '!');

// and the variable a value came from keeps its type
$n = 7;
$f = 0.25;
$x->seven = $n;
$x['quarter'] = $f;
var_dump($n, $f);

echo $x->asXML();
?>
--EXPECT--
int(42)
float(1.5)
bool(true)
NULL
string(3) "42!"
int(7)
float(0.25)
<?xml version="1.0"?>
<root ratio="1.5" quarter="0.25"><count>42!</count><flag>1</flag><none></none><seven>7</seven></root>
