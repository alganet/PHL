--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\ParentNode and ChildNode refuse a fragment or a document type a document cannot take, leaving the doctype in place
--FILE--
<?php
function t($f) { try { $f(); echo "ok\n"; } catch (DOMException $e) { echo "Exception: ", $e->getMessage(), "\n"; } }
function frag($d, ...$items) { $f = $d->createDocumentFragment(); foreach ($items as $i) { $f->append(is_string($i) ? $d->createElement($i) : $i); } return $f; }
$d = Dom\XMLDocument::createEmpty();
t(fn() => $d->append(frag($d, 'a', 'b')));
t(fn() => $d->append(frag($d, 'a', $d->createTextNode('t'))));
t(fn() => $d->append(frag($d, $d->createTextNode('t'), 'a', 'b')));
t(fn() => $d->append(frag($d, $d->createComment('c'))));
t(fn() => $d->append(frag($d)));
t(fn() => $d->append(frag($d, 'root')));
echo $d->saveXml(), "\n";
t(fn() => $d->append(frag($d, 'a', $d->createTextNode('t'))));
t(fn() => $d->append(frag($d, 'x')));
t(fn() => $d->prepend(frag($d, 'x')));
t(fn() => $d->documentElement->before(frag($d, 'x')));
t(fn() => $d->documentElement->after(frag($d, 'p', 'q')));
t(fn() => $d->documentElement->replaceWith(frag($d, 'r')));
echo $d->saveXml(), "\n";
$d2 = Dom\XMLDocument::createFromString('<!DOCTYPE z><z/>'); $dt = $d2->doctype;
$el = $d2->createElement('e');
t(fn() => $el->append($dt));
t(fn() => $el->prepend($dt));
t(fn() => $d2->documentElement->append($dt));
t(fn() => $d2->documentElement->firstChild?->before($dt));
$el->append($d2->createElement('c'));
t(fn() => $el->firstChild->before($dt));
t(fn() => $el->firstChild->replaceWith($dt));
t(fn() => $el->append('s', $dt));
echo $d2->saveXml(), "\n";
echo "-- a refused doctype argument stays put\n";
function t2($d, $l, $f) { try { $f(); echo "$l ok"; } catch (DOMException $e) { echo "$l refused"; } echo " doctype=", var_export($d->doctype !== null, true), "\n"; }
$d3 = Dom\XMLDocument::createFromString('<!DOCTYPE z><z/>'); $dt3 = $d3->doctype;
$e3 = $d3->createElement('e'); $e3->append($d3->createElement('c'));
t2($d3, 'append', fn() => $e3->append('s', $dt3));
t2($d3, 'before', fn() => $e3->firstChild->before('s', $dt3));
t2($d3, 'replaceChildren', fn() => $e3->replaceChildren($dt3));
$m = Dom\XMLDocument::createFromString('<!DOCTYPE z><z><c/></z>'); $mdt = $m->doctype; $me = $m->documentElement;
$x = $m->createElement('x');
try { $me->append($x, 's', $mdt); } catch (DOMException $e) { echo "partial: ", $e->getMessage(), " x parent=", var_export($x->parentNode?->nodeName, true), " doctype=", var_export($m->doctype !== null, true), "\n"; }
$y = $me->firstChild;
try { $me->append($y, $mdt); } catch (DOMException $e) { echo "moved first: c parent=", var_export($y->parentNode?->nodeName, true), "\n"; }
echo $m->saveXml(), "\n";
--EXPECT--
Exception: Cannot have more than one element child in a document
Exception: Cannot insert text as a child of a document
Exception: Cannot insert text as a child of a document
ok
ok
ok
<?xml version="1.0" encoding="UTF-8"?>
<!--c--><root/>
Exception: Cannot insert text as a child of a document
Exception: Cannot have more than one element child in a document
Exception: Cannot have more than one element child in a document
Exception: Cannot have more than one element child in a document
Exception: Cannot have more than one element child in a document
Exception: Cannot have more than one element child in a document
<?xml version="1.0" encoding="UTF-8"?>
<!--c--><root/>
Exception: Cannot insert a document type into anything other than a document
Exception: Cannot insert a document type into anything other than a document
Exception: Cannot insert a document type into anything other than a document
ok
Exception: Cannot insert a document type into anything other than a document
Exception: Cannot insert a document type into anything other than a document
Exception: Cannot insert a document type into anything other than a document
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE z>
<z/>
-- a refused doctype argument stays put
append refused doctype=true
before refused doctype=true
replaceChildren refused doctype=true
partial: Cannot insert a document type into anything other than a document x parent=NULL doctype=true
moved first: c parent=NULL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE z>
<z/>
