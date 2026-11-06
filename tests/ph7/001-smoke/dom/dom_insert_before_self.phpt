--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A node inserted before ITSELF goes before its own next sibling, never becoming its own sibling
--FILE--
<?php
$dom_ibs_mk = static function (): DOMDocument {
    $d = new DOMDocument;
    $d->loadXML('<r><a/><b/></r>');
    return $d;
};
$dom_ibs_try = static function (callable $cb) {
    try { $r = $cb(); }
    catch (Throwable $e) { return get_class($e) . '(' . $e->getCode() . '): ' . $e->getMessage(); }
    return $r instanceof DOMNode ? get_class($r) . ' ' . $r->nodeName : var_export($r, true);
};

// php reads the node as its own reference as "before my next sibling": the
// node stays where it is, and the call answers it.
$d = $dom_ibs_mk();
$r = $d->documentElement;
$a = $r->firstChild;
var_dump($dom_ibs_try(static fn() => $r->insertBefore($a, $a)));
var_dump($d->saveXML($r));
var_dump($a->parentNode === $r, $a->nextSibling->nodeName);

// ...and the tree is still WALKABLE afterwards: a node linked before itself
// would close the child list into a cycle, and every walk of it -- saveXML,
// childNodes, getNodePath -- would run forever.
var_dump($r->childNodes->length, $r->getNodePath(), $r->firstChild->nodeName);

// The last child has no next sibling, so it is appended -- in place again.
$d = $dom_ibs_mk();
$r = $d->documentElement;
$b = $r->lastChild;
var_dump($dom_ibs_try(static fn() => $r->insertBefore($b, $b)));
var_dump($d->saveXML($r));

// A reference node that is not a child at all is Not Found first, and nothing
// is detached.
$d = $dom_ibs_mk();
$r = $d->documentElement;
$n = $d->createElement('n');
var_dump($dom_ibs_try(static fn() => $r->insertBefore($n, $n)));
var_dump($d->saveXML($r));

// The neighbours: a real reference node, and replacing a node with itself.
$d = $dom_ibs_mk();
$r = $d->documentElement;
$a = $r->firstChild;
$b = $r->lastChild;
var_dump($dom_ibs_try(static fn() => $r->insertBefore($a, $b)));
var_dump($d->saveXML($r));
var_dump($dom_ibs_try(static fn() => $r->replaceChild($a, $a)));
var_dump($d->saveXML($r));
var_dump($dom_ibs_try(static fn() => $r->appendChild($a)));
var_dump($d->saveXML($r));
?>
--EXPECT--
string(12) "DOMElement a"
string(15) "<r><a/><b/></r>"
bool(true)
string(1) "b"
int(2)
string(2) "/r"
string(1) "a"
string(12) "DOMElement b"
string(15) "<r><a/><b/></r>"
string(32) "DOMException(8): Not Found Error"
string(15) "<r><a/><b/></r>"
string(12) "DOMElement a"
string(15) "<r><a/><b/></r>"
string(12) "DOMElement a"
string(15) "<r><a/><b/></r>"
string(12) "DOMElement a"
string(15) "<r><b/><a/></r>"
