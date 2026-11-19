--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\DocumentType from Dom\Implementation: a node no document owns answers its collections in php 8.4's classes
--SKIPIF--
<?php
if (!class_exists('Dom\Implementation')) {
    die("skip this build has no Dom\\Implementation\n");
}
--FILE--
<?php
$dt = (new Dom\Implementation())->createDocumentType('html', 'pub', 'sys');
foreach (['childNodes', 'entities', 'notations'] as $n) {
    $v = $dt->$n;
    echo $n, ": ", get_class($v), " (", count($v), ")\n";
}
var_dump($dt->hasChildNodes(), $dt->baseURI, $dt->ownerDocument);
$d = Dom\XMLDocument::createEmpty();
$d->append($i = $d->importNode($dt));
echo "imported: ", get_class($i->childNodes), " ", get_class($i->entities), "\n";
$legacy = (new DOMImplementation())->createDocumentType('html', 'pub', 'sys');
echo "legacy: ", get_class($legacy->childNodes), " ", get_class($legacy->entities), "\n";
--EXPECT--
childNodes: Dom\NodeList (0)
entities: Dom\DtdNamedNodeMap (0)
notations: Dom\DtdNamedNodeMap (0)
bool(false)
string(11) "about:blank"
NULL
imported: Dom\NodeList Dom\DtdNamedNodeMap
legacy: DOMNodeList DOMNamedNodeMap
