--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Invoking a Dom node's private constructor through Reflection is refused
--EXTENSIONS--
dom
--FILE--
<?php
$doc = Dom\XMLDocument::createFromString('<shelf xmlns:b="urn:book"><b:item/></shelf>');
$objects = [
    $doc,
    Dom\HTMLDocument::createEmpty(),
    $doc->documentElement,
    $doc->documentElement->firstChild,
    $doc->documentElement->getInScopeNamespaces()[0],
];
foreach ($objects as $object) {
    $ctor = new ReflectionMethod($object, '__construct');
    try {
        $ctor->invoke($object);
        echo get_class($object), ": constructed\n";
    } catch (Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
// the object is untouched
echo $doc->saveXml(), "\n";
?>
--EXPECT--
Error: Cannot directly construct Dom\XMLDocument, use document methods instead
Error: Cannot directly construct Dom\HTMLDocument, use document methods instead
Error: Cannot directly construct Dom\Element, use document methods instead
Error: Cannot directly construct Dom\Element, use document methods instead
Error: Cannot directly construct Dom\NamespaceInfo, use document methods instead
<?xml version="1.0" encoding="UTF-8"?>
<shelf xmlns:b="urn:book"><b:item/></shelf>
