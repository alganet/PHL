--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOM collections: a keyless nested write ($list[][1] = v) is "Cannot append to" on php 8.4's classes and "without offset" on the 2004 ones
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r a="1"><a/></r>');
$l = new DOMDocument;
$l->loadXML('<r a="1"><a/></r>');
$lists = [
    'Dom\HTMLCollection' => $d->getElementsByTagName('a'),
    'Dom\NodeList' => $d->documentElement->childNodes,
    'Dom\NamedNodeMap' => $d->documentElement->attributes,
    'DOMNodeList' => $l->getElementsByTagName('a'),
    'DOMNamedNodeMap' => $l->documentElement->attributes,
];
foreach ($lists as $label => $c) {
    foreach (['nested' => function () use ($c) { $c[][1] = 1; }, 'compound' => function () use ($c) { $c[][1] .= 'x'; },
              'reference' => function () use ($c) { $x = &$c[][1]; }] as $n => $f) {
        try {
            $f();
            echo "$label $n: ok\n";
        } catch (Throwable $e) {
            echo "$label $n: ", $e->getMessage(), "\n";
        }
    }
}
--EXPECT--
Dom\HTMLCollection nested: Cannot append to Dom\HTMLCollection
Dom\HTMLCollection compound: Cannot append to Dom\HTMLCollection
Dom\HTMLCollection reference: Cannot append to Dom\HTMLCollection
Dom\NodeList nested: Cannot append to Dom\NodeList
Dom\NodeList compound: Cannot append to Dom\NodeList
Dom\NodeList reference: Cannot append to Dom\NodeList
Dom\NamedNodeMap nested: Cannot append to Dom\NamedNodeMap
Dom\NamedNodeMap compound: Cannot append to Dom\NamedNodeMap
Dom\NamedNodeMap reference: Cannot append to Dom\NamedNodeMap
DOMNodeList nested: Cannot access DOMNodeList without offset
DOMNodeList compound: Cannot access DOMNodeList without offset
DOMNodeList reference: Cannot access DOMNodeList without offset
DOMNamedNodeMap nested: Cannot access DOMNamedNodeMap without offset
DOMNamedNodeMap compound: Cannot access DOMNamedNodeMap without offset
DOMNamedNodeMap reference: Cannot access DOMNamedNodeMap without offset
