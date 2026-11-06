--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's textContent is null for every node kind that has no text of its own
--EXTENSIONS--
dom
--FILE--
<?php
$doc = Dom\XMLDocument::createFromString(
    '<!DOCTYPE menu [<!ENTITY dish "soup">]><menu>&dish;<?cook slowly?><![CDATA[raw]]></menu>');
$menu = $doc->documentElement;
$nodes = [
    'document' => $doc,
    'doctype' => $doc->doctype,
    'entity reference' => $menu->firstChild,
    'unknown reference' => $doc->createEntityReference('nope'),
    'predefined reference' => $doc->createEntityReference('amp'),
    'element' => $menu,
    'pi' => $menu->childNodes[1],
    'cdata' => $menu->lastChild,
    'fragment' => $doc->createDocumentFragment(),
    'comment' => $doc->createComment('note'),
];
foreach ($nodes as $label => $node) {
    echo $label, ': ';
    var_dump($node->textContent);
}

// the 2004 tree answers the reference's text
$old = new DOMDocument();
$old->loadXML('<!DOCTYPE menu [<!ENTITY dish "soup">]><menu>&dish;</menu>');
var_dump($old->documentElement->firstChild->textContent);
?>
--EXPECT--
document: NULL
doctype: NULL
entity reference: NULL
unknown reference: NULL
predefined reference: NULL
element: string(7) "soupraw"
pi: string(6) "slowly"
cdata: string(3) "raw"
fragment: string(0) ""
comment: string(4) "note"
string(4) "soup"
