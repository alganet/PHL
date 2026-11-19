--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Node: php 8.4's writer table -- nodeValue, textContent and prefix are readonly where it registers no writer; the document's URL and charset names write
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r a="1"><c/></r>');
$e = $d->documentElement; $a = $e->getAttributeNode('a');
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><p>x</p>', LIBXML_NOERROR);
$t = [[$e,'nodeValue','v'], [$e,'nodeValue',null], [$d,'nodeValue','v'], [$d,'textContent','t'], [$d,'textContent',''], [$e,'prefix','p'], [$a,'prefix','q'],
      [$d,'URL','http://x/'], [$d,'characterSet','ISO-8859-1'], [$d,'charset','UTF-8'], [$d,'inputEncoding','windows-1252'], [$d,'characterSet','bogus'],
      [$h,'URL','http://h/'], [$h,'characterSet','ISO-8859-1'], [$h->doctype,'nodeValue','n'], [$h->doctype,'textContent','n'], [$d->createDocumentFragment(),'nodeValue','f'],
      [$a,'nodeValue','A'], [$d,'children',null], [$d,'URL',5], [$d,'URL',null], [$d,'characterSet',null]];
foreach ($t as [$o, $n, $v]) {
  try { $o->$n = $v; echo get_class($o), "::$n = ", var_export($v, true), " -> ", var_export($o->$n, true), "\n"; }
  catch (Throwable $x) { echo get_class($o), "::$n = ", var_export($v, true), " -> ", get_class($x), ": ", $x->getMessage(), "\n"; }
}
echo $d->saveXml(), "\n";
$t = Dom\XMLDocument::createFromString('<r>t<!--c--><?pi d?><![CDATA[z]]></r>');
foreach ($t->documentElement->childNodes as $k) {
    $k->nodeValue = 'N';
    $k->textContent = $k->textContent . 'T';
}
$f = $t->createDocumentFragment();
$f->textContent = 'frag';
echo $t->saveXml($t->documentElement), " ", $f->textContent, "\n";
--EXPECT--
Dom\Element::nodeValue = 'v' -> Error: Cannot modify readonly property Dom\Element::$nodeValue
Dom\Element::nodeValue = NULL -> Error: Cannot modify readonly property Dom\Element::$nodeValue
Dom\XMLDocument::nodeValue = 'v' -> Error: Cannot modify readonly property Dom\XMLDocument::$nodeValue
Dom\XMLDocument::textContent = 't' -> Error: Cannot modify readonly property Dom\XMLDocument::$textContent
Dom\XMLDocument::textContent = '' -> Error: Cannot modify readonly property Dom\XMLDocument::$textContent
Dom\Element::prefix = 'p' -> Error: Cannot modify readonly property Dom\Element::$prefix
Dom\Attr::prefix = 'q' -> Error: Cannot modify readonly property Dom\Attr::$prefix
Dom\XMLDocument::URL = 'http://x/' -> 'http://x/'
Dom\XMLDocument::characterSet = 'ISO-8859-1' -> 'windows-1252'
Dom\XMLDocument::charset = 'UTF-8' -> 'UTF-8'
Dom\XMLDocument::inputEncoding = 'windows-1252' -> 'windows-1252'
Dom\XMLDocument::characterSet = 'bogus' -> ValueError: Invalid document encoding
Dom\HTMLDocument::URL = 'http://h/' -> 'http://h/'
Dom\HTMLDocument::characterSet = 'ISO-8859-1' -> 'windows-1252'
Dom\DocumentType::nodeValue = 'n' -> Error: Cannot modify readonly property Dom\DocumentType::$nodeValue
Dom\DocumentType::textContent = 'n' -> Error: Cannot modify readonly property Dom\DocumentType::$textContent
Dom\DocumentFragment::nodeValue = 'f' -> Error: Cannot modify readonly property Dom\DocumentFragment::$nodeValue
Dom\Attr::nodeValue = 'A' -> 'A'
Dom\XMLDocument::children = NULL -> Error: Cannot modify readonly property Dom\XMLDocument::$children
Dom\XMLDocument::URL = 5 -> '5'
Dom\XMLDocument::URL = NULL -> TypeError: Cannot assign null to property Dom\Document::$URL of type string
Dom\XMLDocument::characterSet = NULL -> TypeError: Cannot assign null to property Dom\Document::$characterSet of type string
<?xml version="1.0" encoding="windows-1252"?>
<r a="A"><c/></r>
<r>NT<!--NT--><?pi NT?><![CDATA[NT]]></r> frag
