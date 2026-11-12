--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parsed foreign xmlns attribute is a declaration, written once
--DESCRIPTION--
The HTML parser's adjust-foreign-attributes table puts an `xmlns` or
`xmlns:xlink` written on an SVG or MathML element in the xmlns namespace: the
attribute map reports it there, and saveXml() writes the declaration ONCE.
Here it stayed a plain attribute beside the binding the parser mints, so
saveXml() wrote both -- `xmlns="…svg" … xmlns="…svg"`, a document that does
not parse back. And a declaration written through the xmlns door
(setAttributeNS) is an attribute to the HTML serializer, where saveHtml()
dropped it.
--FILE--
<?php
$h = '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="#a" xml:lang="en"><a xlink:title="t"/></svg><math xmlns="http://www.w3.org/1998/Math/MathML" xlink:href="x"/>';
$d = Dom\HTMLDocument::createFromString($h, LIBXML_NOERROR);
foreach ($d->querySelectorAll('svg, svg a, math') as $e) {
    echo $e->localName, ":\n";
    foreach ($e->attributes as $a) echo "  ", $a->name, " local=", $a->localName, " prefix=", var_export($a->prefix, true), " ns=", var_export($a->namespaceURI, true), "\n";
}
echo $d->saveHtml(), "\n";
echo $d->saveXml($d->querySelector('svg')), "\n";
$d = Dom\HTMLDocument::createFromString('<svg></svg>', LIBXML_NOERROR);
$s = $d->querySelector('svg');
$s->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns', 'http://www.w3.org/2000/svg');
$s->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:xlink', 'http://www.w3.org/1999/xlink');
foreach ($s->attributes as $a) echo "  ", $a->name, " local=", $a->localName, " prefix=", var_export($a->prefix, true), " ns=", var_export($a->namespaceURI, true), "\n";
echo $d->saveHtml($s), "\n", $d->saveXml($s), "\n";
--EXPECT--
svg:
  xmlns local=xmlns prefix=NULL ns='http://www.w3.org/2000/xmlns/'
  xmlns:xlink local=xlink prefix='xmlns' ns='http://www.w3.org/2000/xmlns/'
  xlink:href local=href prefix='xlink' ns='http://www.w3.org/1999/xlink'
  xml:lang local=lang prefix='xml' ns='http://www.w3.org/XML/1998/namespace'
a:
  xlink:title local=title prefix='xlink' ns='http://www.w3.org/1999/xlink'
math:
  xmlns local=xmlns prefix=NULL ns='http://www.w3.org/2000/xmlns/'
  xlink:href local=href prefix='xlink' ns='http://www.w3.org/1999/xlink'
<html><head></head><body><svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="#a" xml:lang="en"><a xlink:title="t"></a></svg><math xmlns="http://www.w3.org/1998/Math/MathML" xlink:href="x"></math></body></html>
<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="#a" xml:lang="en"><a xlink:title="t"/></svg>
  xmlns local=xmlns prefix=NULL ns='http://www.w3.org/2000/xmlns/'
  xmlns:xlink local=xlink prefix='xmlns' ns='http://www.w3.org/2000/xmlns/'
<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"></svg>
<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"/>
