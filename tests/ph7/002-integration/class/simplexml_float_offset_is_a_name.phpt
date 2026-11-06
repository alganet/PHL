--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML reads only an integer offset as a position; a float or bool one is a name
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<r><a>first</a><a>second</a></r>');

// writes: 1.0 and true both name the attribute "1" of the first <a>
$x->a[1.0] = 'from a float';
echo $x->asXML();
$x->a[true] = 'from true';
echo $x->asXML();
$x->a[2.5] = 'from 2.5';
echo $x->asXML();

// reads and isset ask for the attribute too
var_dump((string) $x->a[1.0], (string) $x->a[true], isset($x->a[2.5]));
var_dump((string) $x->a[1], isset($x->a[1]));

// unset removes the attribute, not the second <a>
unset($x->a[1.0]);
echo $x->asXML();

// on an attribute list a float position is a name as well
$attrs = $x->a->attributes();
var_dump((string) $attrs[0], (string) $attrs[0.0], isset($attrs[false]));
?>
--EXPECT--
<?xml version="1.0"?>
<r><a 1="from a float">first</a><a>second</a></r>
<?xml version="1.0"?>
<r><a 1="from true">first</a><a>second</a></r>
<?xml version="1.0"?>
<r><a 1="from true" 2.5="from 2.5">first</a><a>second</a></r>
string(9) "from true"
string(9) "from true"
bool(true)
string(6) "second"
bool(true)
<?xml version="1.0"?>
<r><a 2.5="from 2.5">first</a><a>second</a></r>
string(8) "from 2.5"
string(0) ""
bool(false)
