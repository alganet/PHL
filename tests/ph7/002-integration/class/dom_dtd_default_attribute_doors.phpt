--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The 2004 by-name attribute doors see a DTD-declared default value
--EXTENSIONS--
dom
--FILE--
<?php
function order(): DOMElement {
    $doc = new DOMDocument();
    $doc->loadXML('<!DOCTYPE order [<!ATTLIST order status CDATA "open" k:tag CDATA #FIXED "x">]>'
        . '<order xmlns:k="urn:k"/>');
    return $doc->documentElement;
}

$o = order();
var_dump($o->hasAttribute('status'), $o->getAttribute('status'));
var_dump($o->hasAttribute('k:tag'), $o->getAttribute('k:tag'));
// the default is no attribute node of the element
var_dump($o->attributes->length);
try {
    $o->getAttributeNode('status');
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}

// it cannot be removed, and toggling it changes nothing
var_dump($o->removeAttribute('status'), $o->hasAttribute('status'));
var_dump($o->toggleAttribute('status'), $o->toggleAttribute('status', false), $o->toggleAttribute('status', true));
echo $o->ownerDocument->saveXML($o), "\n";

// writing it makes a real attribute
$o = order();
$o->setAttribute('status', 'closed');
var_dump($o->getAttribute('status'), $o->removeAttribute('status'), $o->getAttribute('status'));

// an undeclared name is still absent
var_dump($o->hasAttribute('missing'), $o->getAttributeNode('missing'));
?>
--EXPECT--
bool(true)
string(4) "open"
bool(true)
string(1) "x"
int(0)
Error: Unsupported node type: 16
bool(false)
bool(true)
bool(true)
bool(true)
bool(true)
<order xmlns:k="urn:k"/>
string(6) "closed"
bool(true)
string(4) "open"
bool(false)
bool(false)
