--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Node::$baseURI: php 8.4's reader falls back to the document URL and then about:blank -- an HTML document and a node no document owns included
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$docs = [
  'XML createEmpty' => Dom\XMLDocument::createEmpty(),
  'XML createFromString' => Dom\XMLDocument::createFromString('<r><c/></r>'),
  'HTML createEmpty' => Dom\HTMLDocument::createEmpty(),
  'HTML createFromString' => Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR),
  'implementation createHTMLDocument' => Dom\XMLDocument::createEmpty()->implementation->createHTMLDocument('t'),
  'implementation createDocument' => Dom\XMLDocument::createEmpty()->implementation->createDocument(null, 'r'),
  'legacy DOMDocument' => new DOMDocument,
];
foreach ($docs as $l => $d) {
    $el = $d->documentElement;
    $url = $d->documentURI === null ? 'null' : (str_starts_with($d->documentURI, 'about:') ? $d->documentURI : '(cwd)');
    $base = fn($v) => $v === null ? 'null' : (str_starts_with($v, 'about:') || str_starts_with($v, 'http') ? $v : '(cwd)');
    echo $l, ": documentURI=", $url, " baseURI=", $base($d->baseURI), " element=", $el ? $base($el->baseURI) : '-', "\n";
}
$dt = (new Dom\Implementation())->createDocumentType('html', 'p', 's');
echo "doctype with no document: ", var_export($dt->baseURI, true), "\n";
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><p>x</p>', LIBXML_NOERROR);
$h->URL = 'http://h.example/dir/page.html';
echo "HTML with a URL: ", $h->baseURI, " ", $h->body->baseURI, "\n";
$d = Dom\XMLDocument::createEmpty();
$d->URL = 'http://e.example/x';
$d->append($r = $d->createElement('r'));
$r->setAttributeNS('http://www.w3.org/XML/1998/namespace', 'xml:base', 'sub/');
echo "xml:base: ", $r->baseURI, "\n";
--EXPECT--
XML createEmpty: documentURI=about:blank baseURI=about:blank element=-
XML createFromString: documentURI=(cwd) baseURI=(cwd) element=(cwd)
HTML createEmpty: documentURI=about:blank baseURI=about:blank element=-
HTML createFromString: documentURI=about:blank baseURI=about:blank element=about:blank
implementation createHTMLDocument: documentURI=about:blank baseURI=about:blank element=about:blank
implementation createDocument: documentURI=about:blank baseURI=about:blank element=about:blank
legacy DOMDocument: documentURI=null baseURI=null element=-
doctype with no document: 'about:blank'
HTML with a URL: http://h.example/dir/page.html http://h.example/dir/page.html
xml:base: http://e.example/sub/
