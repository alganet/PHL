--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Writing a SimpleXML attribute list position that holds no attribute warns
--EXTENSIONS--
simplexml
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$x = simplexml_load_string('<r a="1" b="2"/>');
$attrs = $x->attributes();
$attrs[1] = 'second';
$attrs[2] = 'third';
$attrs[7] = 'eighth';
$attrs[-1] = 'before';
echo $x->asXML();

$none = simplexml_load_string('<r/>')->attributes();
$none[0] = 'first';
try {
    $none[3] = ['not', 'text'];
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECTF--

Warning: main(): Cannot change attribute number 2 when only 2 attributes exist in %s on line 5

Warning: main(): Cannot change attribute number 7 when only 2 attributes exist in %s on line 6

Warning: main(): Cannot change attribute number -1 when only 0 attributes exist in %s on line 7
<?xml version="1.0"?>
<r a="1" b="second"/>

Warning: main(): Cannot change attribute number 0 when only 0 attributes exist in %s on line 11
It's not possible to assign a complex type to attributes, array given
