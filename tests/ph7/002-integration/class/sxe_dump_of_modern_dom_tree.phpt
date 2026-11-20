--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML dumps a tree made by the modern DOM through that DOM's serializer
--FILE--
<?php
$x = Dom\XMLDocument::createFromString('<r xmlns:p="urn:p"><p:a b="1">t</p:a></r>');
echo simplexml_import_dom($x)->asXML(), "\n";
$h = Dom\HTMLDocument::createFromString('<!doctype html><p>x<br>y</p>', LIBXML_NOERROR);
echo simplexml_import_dom($h)->asXML(), "\n";
$d = Dom\XMLDocument::createEmpty();
$r = $d->appendChild($d->createElementNS('urn:a', 'r'));
$r->appendChild($d->createElementNS('urn:b', 'b:c'));
echo simplexml_import_dom($d)->asXML(), "\n";
echo simplexml_import_dom($r)->asXML(), "\n";
$h2 = Dom\HTMLDocument::createFromString('<!doctype html><svg><g/></svg>', LIBXML_NOERROR);
echo simplexml_import_dom($h2->body)->asXML(), "\n";
$x = Dom\XMLDocument::createFromString('<r xmlns:p="urn:p"><p:a b="1">t<c/></p:a></r>');
$s = simplexml_import_dom($x);
echo $s->saveXML(), "\n";
echo $s->children('urn:p')->a->asXML(), "\n";
$f = __DIR__ . '/sxe_modern_dump.tmp'; var_dump($s->asXML($f)); echo file_get_contents($f), "\n"; unlink($f);
$l = new DOMDocument(); $l->loadXML('<r><a/></r>');
echo simplexml_import_dom($l)->asXML();
$sl = simplexml_load_string('<q><w/></q>');
$m = Dom\import_simplexml($sl);
$m->appendChild($m->ownerDocument->createElementNS('urn:z', 'z'));
echo $sl->asXML(), "\n";
$h = Dom\HTMLDocument::createFromString('<!doctype html><p>a</p>', LIBXML_NOERROR);
$hs = simplexml_import_dom($h);
echo $hs->body->asXML(), "\n";
$f = __DIR__ . '/sxe_modern_dump.tmp'; var_dump($hs->asXML($f)); echo file_get_contents($f), "\n"; unlink($f);
--EXPECT--
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:p="urn:p"><p:a b="1">t</p:a></r>
<html xmlns="http://www.w3.org/1999/xhtml"><head></head><body><p>x<br />y</p></body></html>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><b:c xmlns:b="urn:b"/></r>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:a"><b:c xmlns:b="urn:b"/></r>
<body xmlns="http://www.w3.org/1999/xhtml"><svg xmlns="http://www.w3.org/2000/svg"><g/></svg></body>
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:p="urn:p"><p:a b="1">t<c/></p:a></r>
<p:a xmlns:p="urn:p" b="1">t<c/></p:a>
bool(true)
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns:p="urn:p"><p:a b="1">t<c/></p:a></r>
<?xml version="1.0"?>
<r><a/></r>
<?xml version="1.0"?>
<q><w/><z/></q>

<body xmlns="http://www.w3.org/1999/xhtml"><p>a</p></body>
bool(true)
<html xmlns="http://www.w3.org/1999/xhtml"><head></head><body><p>a</p></body></html>
