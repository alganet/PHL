--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
C14N() of a modern document writes no default namespace nobody spelled
--DESCRIPTION--
The HTML parser and createElementNS() put an element in its namespace without
writing a declaration: php's namespace map has none, so its canonicalizer
writes no `xmlns=` for a parsed `<svg>`, `<math>` or HTML element. Here every
minted default binding was canonicalized as a declaration. A prefixed binding
an attribute needs (`xmlns:xlink`) is still written, and so is a default one
the document spelled.
--FILE--
<?php
foreach (['<svg><g/></svg>', '<svg xlink:href="a"/>', '<p>x</p>', '<math><mi>x</mi></math>', '<svg xmlns="http://www.w3.org/2000/svg"/>', '<div><svg><circle/></svg></div>'] as $h) {
    $d = Dom\HTMLDocument::createFromString($h, LIBXML_NOERROR);
    $b = $d->body;
    echo "== $h\n", $b->firstChild->C14N(), "\n", $b->C14N(), "\n", $b->firstChild->C14N(true), "\n";
}
$x = Dom\XMLDocument::createFromString('<r xmlns="urn:a"><c xmlns:p="urn:p" p:q="1"/></r>');
echo $x->C14N(), "\n", $x->documentElement->firstChild->C14N(), "\n";
$y = Dom\XMLDocument::createEmpty();
$e = $y->createElementNS('urn:z', 'z'); $y->appendChild($e);
$e->appendChild($y->createElementNS('urn:z', 'k'));
$e->appendChild($y->createElementNS('urn:w', 'w:k'));
echo $y->C14N(), "\n", $e->firstChild->C14N(), "\n";
$h = Dom\HTMLDocument::createEmpty();
$s = $h->createElementNS('http://www.w3.org/2000/svg', 'svg'); $h->appendChild($s);
$s->appendChild($h->createElementNS('http://www.w3.org/1999/xhtml', 'p'));
echo $h->C14N(), "\n";
$s->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns', 'http://www.w3.org/2000/svg');
echo $h->C14N(), "\n";
$o = new DOMDocument; $o->loadXML('<r xmlns="urn:a"><c/></r>'); echo $o->C14N(), "\n";
--EXPECT--
== <svg><g/></svg>
<svg><g></g></svg>
<body><svg><g></g></svg></body>
<svg><g></g></svg>
== <svg xlink:href="a"/>
<svg xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="a"></svg>
<body><svg xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="a"></svg></body>
<svg xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="a"></svg>
== <p>x</p>
<p>x</p>
<body><p>x</p></body>
<p>x</p>
== <math><mi>x</mi></math>
<math><mi>x</mi></math>
<body><math><mi>x</mi></math></body>
<math><mi>x</mi></math>
== <svg xmlns="http://www.w3.org/2000/svg"/>
<svg xmlns="http://www.w3.org/2000/svg"></svg>
<body><svg xmlns="http://www.w3.org/2000/svg"></svg></body>
<svg xmlns="http://www.w3.org/2000/svg"></svg>
== <div><svg><circle/></svg></div>
<div><svg><circle></circle></svg></div>
<body><div><svg><circle></circle></svg></div></body>
<div><svg><circle></circle></svg></div>
<r xmlns="urn:a"><c xmlns:p="urn:p" p:q="1"></c></r>
<c xmlns="urn:a" xmlns:p="urn:p" p:q="1"></c>
<z><k></k><w:k xmlns:w="urn:w"></w:k></z>
<k></k>
<svg><p></p></svg>
<svg xmlns="http://www.w3.org/2000/svg"><p></p></svg>
<r xmlns="urn:a"><c></c></r>
