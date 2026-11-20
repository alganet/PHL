--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modern notation dumps no publicId/systemId rows; the 2004 one dumps both
--FILE--
<?php
$xml = '<!DOCTYPE r [<!NOTATION n PUBLIC "pub" "sys">]><r/>';
$m = Dom\XMLDocument::createFromString($xml);
print_r($m->doctype->notations->getNamedItem('n'));
echo "\n";
$l = new DOMDocument; $l->loadXML($xml);
print_r($l->doctype->notations->getNamedItem('n'));
echo "\n";
--EXPECT--
Dom\Notation Object
(
    [nodeType] => 12
    [nodeName] => n
    [baseURI] => about:blank
    [isConnected] => 
    [parentNode] => 
    [parentElement] => 
    [childNodes] => (object value omitted)
    [firstChild] => 
    [lastChild] => 
    [previousSibling] => 
    [nextSibling] => 
    [nodeValue] => 
    [textContent] => 
)

DOMNotation Object
(
    [publicId] => pub
    [systemId] => sys
    [nodeName] => n
    [nodeValue] => 
    [nodeType] => 12
    [parentNode] => 
    [parentElement] => 
    [childNodes] => (object value omitted)
    [firstChild] => 
    [lastChild] => 
    [previousSibling] => 
    [nextSibling] => 
    [attributes] => 
    [isConnected] => 
    [namespaceURI] => 
    [prefix] => 
    [localName] => 
    [baseURI] => 
    [textContent] => 
)

