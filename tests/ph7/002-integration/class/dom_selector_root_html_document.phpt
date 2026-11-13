--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
:root matches under a Dom\HTMLDocument and a document fragment
--DESCRIPTION--
A Dom\HTMLDocument's node is libxml's HTML document type (php answers its
nodeType 13), and :root asked only whether an element's parent was the XML
document type, so it matched nothing in an HTML document -- nor under a document fragment,
which php's own test takes as a root's parent as well.
--FILE--
<?php
$h = Dom\HTMLDocument::createFromString('<p>x</p><svg><g/></svg>', LIBXML_NOERROR);
foreach ([':root', 'html:root', ':ROOT', ':root > body', ':root p', 'p:root', ':not(:root)', 'svg:root', ':is(:root)'] as $s) {
  echo "H $s: ", implode(',', array_map(fn($e) => $e->localName, iterator_to_array($h->querySelectorAll($s)))), "\n";
}
var_dump($h->documentElement->matches(':root'), $h->body->closest(':root')?->localName);
$x = Dom\XMLDocument::createFromString('<r><c/></r>');
echo "X :root: ", $x->querySelector(':root')->localName, "\n";
$f = $h->createDocumentFragment(); $f->append($h->createElement('div'));
echo "F :root: ", $f->querySelector(":root")?->localName, " ", count($f->querySelectorAll(":root > *")), "\n";

--EXPECT--
H :root: html
H html:root: html
H :ROOT: html
H :root > body: body
H :root p: p
H p:root: 
H :not(:root): head,body,p,svg,g
H svg:root: 
H :is(:root): html
bool(true)
string(4) "html"
X :root: r
F :root: div 0
