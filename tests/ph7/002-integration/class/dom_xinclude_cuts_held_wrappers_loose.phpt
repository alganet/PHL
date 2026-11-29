--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
xinclude() cuts every wrapper inside an xi:include loose before libxml frees that subtree (Invalid State, Couldn't fetch, a kept list stops at it), and leaves no marker behind a failed include
--SKIPIF--
<?php
if (!class_exists('DOMDocument')) {
    die("skip this build has no DOM\n");
}
--FILE--
<?php
// relative to the working directory (the document has no base): an absolute
// Windows path is no URI an href can carry
$inc_path = "phl-xinclude-sever-" . getmypid() . ".xml";
file_put_contents($inc_path, '<inc><q>included</q></inc>');
$doc = new DOMDocument();
$doc->loadXML('<root xmlns:xi="http://www.w3.org/2001/XInclude"><a><xi:include href="nonexistent"><xi:fallback><f x="1">fb<g/></f></xi:fallback></xi:include></a><b><xi:include href="' . $inc_path . '"/></b><c>keep</c></root>');
$xp = new DOMXPath($doc);
$list = $xp->query('//f | //g | //c | //xi:include | //@x');
$inc = $doc->getElementsByTagNameNS('http://www.w3.org/2001/XInclude', 'include');
$held = iterator_to_array($list);
$a = $doc->documentElement->firstChild;
var_dump(@$doc->xinclude());
foreach ($held as $n) { try { var_dump($n->nodeName); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; } }
try { $held[0]->appendChild($doc->createElement('z')); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump($a->nodeName, $a->firstChild->nodeName);
echo preg_replace('/ xml:base="[^"]*"/', '', $doc->saveXML());
var_dump($inc->length);
var_dump($list->length);
foreach ($list as $n) { try { var_dump($n->nodeName); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; } }
$m = Dom\XMLDocument::createFromString('<root xmlns:xi="http://www.w3.org/2001/XInclude"><xi:include href="nope"><xi:fallback><k/></xi:fallback></xi:include></root>');
$k = $m->getElementsByTagName('k')[0];
var_dump(@$m->xinclude());
try { var_dump($k->nodeName); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
echo $m->saveXml(), "\n";
unlink($inc_path);
$d = new DOMDocument;
$d->loadXML('<r xmlns:xi="http://www.w3.org/2001/XInclude"><xi:include href="nope1"/><x/><xi:include href="nope2"><xi:fallback>t</xi:fallback></xi:include></r>');
var_dump(@$d->xinclude());
// a failed include with no fallback stays in the tree on libxml 2.9 and is
// dropped on 2.13+; php answers per its build, so it is taken out here
foreach (iterator_to_array($d->documentElement->childNodes) as $c) {
    if ($c->nodeName === 'xi:include' && $c->getAttribute('href') === 'nope1') { $c->remove(); }
}
var_dump($d->documentElement->childNodes->length);
foreach ($d->documentElement->childNodes as $c) var_dump($c->nodeType, $c->nodeName);
echo $d->saveXML();
--EXPECT--
int(2)
DOMException: Invalid State Error
DOMException: Invalid State Error
DOMException: Invalid State Error
DOMException: Invalid State Error
DOMException: Invalid State Error
string(1) "c"
Error: Couldn't fetch DOMElement
string(1) "a"
string(1) "f"
<?xml version="1.0"?>
<root xmlns:xi="http://www.w3.org/2001/XInclude"><a><f x="1">fb<g/></f></a><b><inc><q>included</q></inc></b><c>keep</c></root>
int(0)
int(6)
DOMException: Invalid State Error
int(1)
DOMException: Invalid State Error
<?xml version="1.0" encoding="UTF-8"?>
<root xmlns:xi="http://www.w3.org/2001/XInclude"><k/></root>
int(-1)
int(2)
int(1)
string(1) "x"
int(3)
string(5) "#text"
<?xml version="1.0"?>
<r xmlns:xi="http://www.w3.org/2001/XInclude"><x/>t</r>
