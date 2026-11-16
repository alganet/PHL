--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOM node object built without its constructor answers Couldn't fetch
--FILE--
<?php
// A DOM node object with no node behind it answers every method with php's
// "Couldn't fetch <class>"; a DOMDocument's loaders build the document instead.
$el = (new ReflectionClass('DOMElement'))->newInstanceWithoutConstructor();
foreach (['hasAttributes', 'getAttributeNames', 'normalize', 'C14N'] as $m) {
    try { $el->$m(); echo "$m ran\n"; } catch (Error $e) { echo "$m: ", $e->getMessage(), "\n"; }
}
try { $el->setAttribute('a', 'b'); } catch (Error $e) { echo $e->getMessage(), "\n"; }
class MyEl extends DOMElement { function __construct() {} }
try { (new MyEl)->getAttribute('x'); } catch (Error $e) { echo $e->getMessage(), "\n"; }
$n = (new ReflectionClass('Dom\Element'))->newInstanceWithoutConstructor();
try { $n->hasAttributes(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
$d = (new ReflectionClass('DOMDocument'))->newInstanceWithoutConstructor();
try { $d->saveXML(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump($d->loadXML('<root><a/></root>'));
echo $d->saveXML();
try { serialize($el); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
// lists and the implementation need no node
var_dump(count((new ReflectionClass('DOMNodeList'))->newInstanceWithoutConstructor()));
// constructed nodes are untouched
$t = new DOMText('hi'); var_dump($t->isWhitespaceInElementContent(), (new DOMElement('p'))->hasAttributes());
--EXPECT--
hasAttributes: Couldn't fetch DOMElement
getAttributeNames: Couldn't fetch DOMElement
normalize: Couldn't fetch DOMElement
C14N: Couldn't fetch DOMElement
Couldn't fetch DOMElement
Couldn't fetch MyEl
Couldn't fetch Dom\Element
Couldn't fetch DOMDocument
bool(true)
<?xml version="1.0"?>
<root><a/></root>
Serialization of 'DOMElement' is not allowed, unless serialization methods are implemented in a subclass
int(0)
bool(false)
bool(false)
