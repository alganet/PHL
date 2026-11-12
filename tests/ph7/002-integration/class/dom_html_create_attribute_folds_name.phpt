--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An HTML document's createAttribute() folds the name to ASCII lowercase
--DESCRIPTION--
On a Dom\HTMLDocument, createAttribute('TITLE') makes `title` -- the ASCII
letters folded, anything else kept (`ÀB` is `Àb`) -- as setAttribute() and
toggleAttribute() on its elements fold. A Dom\XMLDocument, and DOMDocument
even when loadHTML() filled it, keep the name as written. Here the HTML
factory kept it too, so `XMLNS` stayed spelled that way.
--FILE--
<?php
$x = Dom\XMLDocument::createEmpty(); $a = $x->createAttribute('DATA-X'); echo "xml: ", $a->name, "\n";
$l = new DOMDocument; @$l->loadHTML('<p>x</p>'); $a = $l->createAttribute('DATA-X'); echo "legacy html: ", $a->name, "\n";
$h = Dom\HTMLDocument::createEmpty(); foreach (['ÀB', 'aBc', 'X1Y'] as $n) { $a = $h->createAttribute($n); echo "html $n: ", $a->name, " ", $a->localName, "\n"; }
$e = $h->createElement('DIV'); $e->setAttributeNode($h->createAttribute('TITLE')); echo $h->saveHtml($e), "\n";
$d = Dom\HTMLDocument::createFromString("<p>x</p>", LIBXML_NOERROR);
$p = $d->querySelector('p');
foreach (['XMLNS', 'Xmlns:A', 'DATA-X', 'xmlns'] as $n) {
    $q = $p->cloneNode();
    try { $q->toggleAttribute($n); echo "toggle $n: ", $d->saveHtml($q), " ", implode(",", array_map(fn($a) => $a->name . "|" . var_export($a->namespaceURI, true), iterator_to_array($q->attributes))), "\n"; } catch (Throwable $e) { echo "toggle $n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    $q = $p->cloneNode();
    try { $q->setAttribute($n, "v"); echo "set $n: ", $d->saveHtml($q), "\n"; } catch (Throwable $e) { echo "set $n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    try { $a = $d->createAttribute($n); echo "create $n: ", $a->name, " ", $a->localName, "\n"; } catch (Throwable $e) { echo "create $n: ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
--EXPECT--
xml: DATA-X
legacy html: DATA-X
html ÀB: Àb Àb
html aBc: abc abc
html X1Y: x1y x1y
<div title=""></div>
toggle XMLNS: <p xmlns=""></p> xmlns|NULL
set XMLNS: <p xmlns="v"></p>
create XMLNS: xmlns xmlns
toggle Xmlns:A: <p xmlns:a=""></p> xmlns:a|NULL
set Xmlns:A: <p xmlns:a="v"></p>
create Xmlns:A: xmlns:a xmlns:a
toggle DATA-X: <p data-x=""></p> data-x|NULL
set DATA-X: <p data-x="v"></p>
create DATA-X: data-x data-x
toggle xmlns: <p xmlns=""></p> xmlns|NULL
set xmlns: <p xmlns="v"></p>
create xmlns: xmlns xmlns
