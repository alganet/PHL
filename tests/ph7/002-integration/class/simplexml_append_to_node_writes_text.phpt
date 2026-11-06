--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Appending to a single non-root SimpleXML node writes its text
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<r><a k="1">old</a><b><c>deep</c></b></r>');

$a = $x->a[0];
$a[] = 'new';
echo $x->asXML();

$c = $x->b->c[0];
$c[] = 'deeper';
echo $x->asXML();

try {
    $x[] = 'v';
} catch (ValueError $e) {
    echo 'root: ', $e->getMessage(), "\n";
}
?>
--EXPECT--
<?xml version="1.0"?>
<r><a k="1">new</a><b><c>deep</c></b></r>
<?xml version="1.0"?>
<r><a k="1">new</a><b><c>deeper</c></b></r>
root: Cannot append to an attribute list
