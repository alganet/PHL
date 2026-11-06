--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An entity reference reads its children from the document's current declaration
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<!DOCTYPE note [<!ENTITY who "world">]><note>hello &who;</note>');
$ref = $doc->documentElement->lastChild;
$kids = $ref->childNodes;

echo "declared:\n";
var_dump($kids->length, $ref->hasChildNodes(), $ref->firstChild?->nodeName, $ref->lastChild?->nodeName);

// once the doctype is gone, nothing declares the name any more
$doc->removeChild($doc->doctype);
echo "undeclared:\n";
var_dump($kids->length, $ref->hasChildNodes(), $ref->firstChild, $ref->lastChild);
foreach ($kids as $kid) {
    echo "never\n";
}
echo $doc->saveXML($doc->documentElement), "\n";
?>
--EXPECT--
declared:
int(1)
bool(true)
string(3) "who"
string(3) "who"
undeclared:
int(0)
bool(false)
NULL
NULL
<note>hello &who;</note>
