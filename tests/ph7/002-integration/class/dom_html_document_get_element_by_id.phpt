--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a parsed id attribute is an ID, in document order, and setAttributeNode() makes one too
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$src = '<!DOCTYPE html><b id="x">1<p id="x">2</b>3</p><template><i id="t">t</i></template>'
     . '<svg><g id="s"/></svg><div id="dup">a</div><div id="dup">b</div>'
     . '<table><span id="f">fost</span><tr><td>c</td></tr></table>';
$d = Dom\HTMLDocument::createFromString($src, LIBXML_NOERROR);
foreach (['x', 't', 's', 'dup', 'f', 'nope'] as $id) {
    $e = $d->getElementById($id);
    echo $id, ": ", $e ? $e->tagName . " [" . $e->textContent . "] in " . $e->parentNode?->nodeName : "null", "\n";
}
$d->getElementById('dup')->remove();
echo "after remove: ", $d->getElementById('dup')?->textContent, "\n";

$h = Dom\HTMLDocument::createFromString('<div id="q">x</div>', LIBXML_NOERROR);
echo "no doctype: ", $h->getElementById('q')?->tagName, " / ", $h->querySelector('#q')?->tagName, "\n";

$d = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR);
$d->querySelector('p')->setAttribute('id', 'a');
echo "setAttribute: ", $d->getElementById('a')?->tagName, "\n";
$q = $d->createElement('q');
$q->setAttributeNS(null, 'id', 'b');
$d->body->append($q);
echo "setAttributeNS: ", $d->getElementById('b')?->tagName, "\n";
$r = $d->createElement('r');
$at = $d->createAttribute('id');
$at->value = 'c';
$r->setAttributeNode($at);
$d->body->append($r);
echo "setAttributeNode: ", $d->getElementById('c')?->tagName, "\n";

$x = Dom\XMLDocument::createFromString('<r/>');
$x->documentElement->setAttribute('id', 'z');
echo "XML document: ", var_export($x->getElementById('z'), true), "\n";
--EXPECT--
x: B [1] in BODY
t: I [t] in #document-fragment
s: g [] in svg
dup: DIV [a] in BODY
f: SPAN [fost] in BODY
nope: null
after remove: b
no doctype: DIV / DIV
setAttribute: P
setAttributeNS: Q
setAttributeNode: R
XML document: NULL
