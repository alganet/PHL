--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOM methods refuse an unconstructed node argument with "Couldn't fetch"
--DESCRIPTION--
php's DOM_GET_OBJ is asked of each node argument as well as the receiver:
a node object with nothing behind it -- built by newInstanceWithoutConstructor()
-- refuses the call with Error "Couldn't fetch <its class>", a subclass by
its own name. The variadic mutators (append, prepend, after, replaceWith)
read their arguments their own way and say nothing.
--FILE--
<?php
$u = (new ReflectionClass('DOMElement'))->newInstanceWithoutConstructor();
$doc = new DOMDocument; $doc->loadXML('<r><a/></r>'); $r = $doc->documentElement; $a = $r->firstChild;
$calls = [
  'importNode' => fn() => $doc->importNode($u),
  'adoptNode' => fn() => $doc->adoptNode($u),
  'appendChild' => fn() => $r->appendChild($u),
  'insertBefore(u)' => fn() => $r->insertBefore($u),
  'insertBefore(x,u)' => fn() => $r->insertBefore($doc->createElement('x'), $u),
  'replaceChild(u,a)' => fn() => $r->replaceChild($u, $a),
  'replaceChild(x,u)' => fn() => $r->replaceChild($doc->createElement('x'), $u),
  'removeChild(u)' => fn() => $r->removeChild($u),
  'isSameNode' => fn() => $r->isSameNode($u),
  'isEqualNode' => fn() => $r->isEqualNode($u),
  'contains' => fn() => $r->contains($u),
  'compareDocumentPosition' => fn() => $r->compareDocumentPosition($u),
  'append' => fn() => $r->append($u),
  'prepend' => fn() => $r->prepend($u),
  'after' => fn() => $a->after($u),
  'replaceWith' => fn() => $a->replaceWith($u),
  'setAttributeNode' => fn() => $r->setAttributeNode((new ReflectionClass('DOMAttr'))->newInstanceWithoutConstructor()),
  'u->appendChild' => fn() => $u->appendChild($a),
  'u->nodeName' => fn() => $u->nodeName,
  'u->getAttribute' => fn() => $u->getAttribute('x'),
];
foreach ($calls as $n => $f) {
  try { $r2 = $f(); echo "$n: ", is_object($r2) ? get_class($r2) : var_export($r2, true), "\n"; }
  catch (Throwable $e) { echo "$n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo "-- modern and subclasses\n";
class MyEl extends DOMElement {}
$hd = Dom\HTMLDocument::createEmpty();
$hr = $hd->appendChild($hd->createElement('r'));
$hu = (new ReflectionClass('Dom\HTMLElement'))->newInstanceWithoutConstructor();
$m = (new ReflectionClass('MyEl'))->newInstanceWithoutConstructor();
$more = [
    'modern appendChild' => fn() => $hr->appendChild($hu),
    'modern importNode' => fn() => $hd->importNode($hu),
    'modern append' => fn() => $hr->append($hu),
    'subclass arg' => fn() => $r->appendChild($m),
    'valid arg' => fn() => $r->appendChild($doc->createElement('k')),
];
foreach ($more as $n => $f) {
    try { $r2 = $f(); echo "$n: ", is_object($r2) ? get_class($r2) : var_export($r2, true), "\n"; }
    catch (Throwable $e) { echo "$n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}

--EXPECT--
importNode: Error: Couldn't fetch DOMElement
adoptNode: Error: Couldn't fetch DOMElement
appendChild: Error: Couldn't fetch DOMElement
insertBefore(u): Error: Couldn't fetch DOMElement
insertBefore(x,u): Error: Couldn't fetch DOMElement
replaceChild(u,a): Error: Couldn't fetch DOMElement
replaceChild(x,u): Error: Couldn't fetch DOMElement
removeChild(u): Error: Couldn't fetch DOMElement
isSameNode: Error: Couldn't fetch DOMElement
isEqualNode: Error: Couldn't fetch DOMElement
contains: Error: Couldn't fetch DOMElement
compareDocumentPosition: Error: Couldn't fetch DOMElement
append: NULL
prepend: NULL
after: NULL
replaceWith: NULL
setAttributeNode: Error: Couldn't fetch DOMAttr
u->appendChild: Error: Couldn't fetch DOMElement
u->nodeName: DOMException: Invalid State Error
u->getAttribute: Error: Couldn't fetch DOMElement
-- modern and subclasses
modern appendChild: Error: Couldn't fetch Dom\HTMLElement
modern importNode: Error: Couldn't fetch Dom\HTMLElement
modern append: NULL
subclass arg: Error: Couldn't fetch MyEl
valid arg: DOMElement
