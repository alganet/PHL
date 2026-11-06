--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Appending to a SimpleXML attribute list throws a plain Error
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<r><a k="1"/></r>');

$attrs = $x->a->attributes();
try {
    $attrs[] = 'v';
} catch (Throwable $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}

// the root element's refusal has the same words, as a ValueError
try {
    $x[] = 'v';
} catch (Throwable $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
echo $x->asXML();
?>
--EXPECT--
Error: Cannot append to an attribute list
ValueError: Cannot append to an attribute list
<?xml version="1.0"?>
<r><a k="1"/></r>
