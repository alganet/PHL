--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone of a Dom\HTMLDocument writes like the original: the bindings the parser minted stay unwritten, the ones a source spelled stay written
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$h = Dom\HTMLDocument::createFromString('<p>foo</p><svg><g xlink:href="#a"/></svg><math><mi>x</mi></math>', LIBXML_NOERROR);
$c = clone $h;
foreach (['original' => $h, 'clone' => $c] as $label => $d) {
    echo "$label html: ", $d->saveHtml(), "\n";
    echo "$label xml:  ", $d->saveXml($d->documentElement), "\n";
    echo "$label outer: ", $d->documentElement->outerHTML, "\n";
}
$x = Dom\XMLDocument::createFromString('<r xmlns="urn:r" xmlns:p="urn:p"><p:c/></r>');
$cx = clone $x;
echo "xml original: ", $x->saveXml($x->documentElement), "\n";
echo "xml clone:    ", $cx->saveXml($cx->documentElement), "\n";
var_dump($c->documentElement->namespaceURI, $c->querySelector('g')->namespaceURI);
--EXPECT--
original html: <html><head></head><body><p>foo</p><svg><g xlink:href="#a"></g></svg><math><mi>x</mi></math></body></html>
original xml:  <html xmlns="http://www.w3.org/1999/xhtml"><head></head><body><p>foo</p><svg xmlns="http://www.w3.org/2000/svg"><g xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="#a"/></svg><math xmlns="http://www.w3.org/1998/Math/MathML"><mi>x</mi></math></body></html>
original outer: <html><head></head><body><p>foo</p><svg><g xlink:href="#a"></g></svg><math><mi>x</mi></math></body></html>
clone html: <html><head></head><body><p>foo</p><svg><g xlink:href="#a"></g></svg><math><mi>x</mi></math></body></html>
clone xml:  <html xmlns="http://www.w3.org/1999/xhtml"><head></head><body><p>foo</p><svg xmlns="http://www.w3.org/2000/svg"><g xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="#a"/></svg><math xmlns="http://www.w3.org/1998/Math/MathML"><mi>x</mi></math></body></html>
clone outer: <html><head></head><body><p>foo</p><svg><g xlink:href="#a"></g></svg><math><mi>x</mi></math></body></html>
xml original: <r xmlns="urn:r" xmlns:p="urn:p"><p:c/></r>
xml clone:    <r xmlns="urn:r" xmlns:p="urn:p"><p:c/></r>
string(28) "http://www.w3.org/1999/xhtml"
string(26) "http://www.w3.org/2000/svg"
