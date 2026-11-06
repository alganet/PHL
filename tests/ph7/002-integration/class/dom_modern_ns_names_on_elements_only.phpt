--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's namespace name properties exist on elements and attributes only
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$doc = Dom\XMLDocument::createFromString('<!DOCTYPE note><n:note xmlns:n="urn:n" n:k="v"><!--c--></n:note>');
$note = $doc->documentElement;

foreach (['doctype' => $doc->doctype, 'comment' => $note->firstChild] as $label => $node) {
    echo "$label:\n";
    var_dump(property_exists($node, 'prefix'), isset($node->localName));
    var_dump($node->namespaceURI);
}

// the element and the attribute answer all three
$attr = $note->getAttributeNodeNS('urn:n', 'k');
foreach ([$note, $attr] as $node) {
    var_dump($node->prefix, $node->localName, $node->namespaceURI);
}
?>
--EXPECTF--
doctype:
bool(false)
bool(false)

Warning: Undefined property: Dom\DocumentType::$namespaceURI in %s on line 8
NULL
comment:
bool(false)
bool(false)

Warning: Undefined property: Dom\Comment::$namespaceURI in %s on line 8
NULL
string(1) "n"
string(4) "note"
string(5) "urn:n"
string(1) "n"
string(1) "k"
string(5) "urn:n"
