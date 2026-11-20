--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parsed foreign element's own xmlns that binds another default than its namespace is not written by saveXml
--FILE--
<?php
foreach (['<svg xmlns="urn:x"><g/></svg>', '<svg xmlns:p="urn:p" p:a="1"><p:g/></svg>', '<math xmlns="urn:m"><mi/></math>', '<svg xmlns:xlink="urn:wrong"><a xlink:href="x"/></svg>', '<div xmlns:p="urn:p"><span/></div>', '<svg><g xmlns="http://www.w3.org/2000/svg"/></svg>', '<svg xmlns="http://www.w3.org/1999/xhtml"><g/></svg>'] as $s) {
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s, LIBXML_NOERROR);
  $e = $d->body->firstChild;
  echo json_encode($s), "\n  xml: ", $d->saveXml($e), "\n  html: ", $d->saveHtml($e), "\n";
  foreach ($e->attributes as $a) echo "  attr ", $a->name, " ns=", var_export($a->namespaceURI, true), "\n";
}
foreach (['<svg><g xmlns="urn:y"><rect/></g></svg>', '<svg><g xmlns=""/></svg>', '<math><mi xmlns="urn:q"/></math>', '<svg xmlns="urn:x" xmlns:xlink="http://www.w3.org/1999/xlink"><a xlink:href="u"/></svg>', '<svg><foreignObject><div xmlns="urn:d"/></foreignObject></svg>', '<svg><g xmlns:xlink="urn:o"><a xlink:href="v"/></g></svg>'] as $s) {
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s, LIBXML_NOERROR);
  $e = $d->body->firstChild;
  echo json_encode($s), "\n  xml: ", $d->saveXml($e), "\n";
}
echo Dom\HTMLDocument::createFromString('<!doctype html><svg xmlns="urn:x"/>', LIBXML_NOERROR)->saveXml(), "\n";
--EXPECT--
"<svg xmlns=\"urn:x\"><g\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><g/></svg>
  html: <svg xmlns="urn:x"><g></g></svg>
  attr xmlns ns='http://www.w3.org/2000/xmlns/'
"<svg xmlns:p=\"urn:p\" p:a=\"1\"><p:g\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:p="urn:p" p:a="1"><p:g/></svg>
  html: <svg xmlns:p="urn:p" p:a="1"><p:g></p:g></svg>
  attr xmlns:p ns=NULL
  attr p:a ns=NULL
"<math xmlns=\"urn:m\"><mi\/><\/math>"
  xml: <math xmlns="http://www.w3.org/1998/Math/MathML"><mi/></math>
  html: <math xmlns="urn:m"><mi></mi></math>
  attr xmlns ns='http://www.w3.org/2000/xmlns/'
"<svg xmlns:xlink=\"urn:wrong\"><a xlink:href=\"x\"\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="urn:wrong"><a xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="x"/></svg>
  html: <svg xmlns:xlink="urn:wrong"><a xlink:href="x"></a></svg>
  attr xmlns:xlink ns='http://www.w3.org/2000/xmlns/'
"<div xmlns:p=\"urn:p\"><span\/><\/div>"
  xml: <div xmlns="http://www.w3.org/1999/xhtml" xmlns:p="urn:p"><span></span></div>
  html: <div xmlns:p="urn:p"><span></span></div>
  attr xmlns:p ns=NULL
"<svg><g xmlns=\"http:\/\/www.w3.org\/2000\/svg\"\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><g xmlns="http://www.w3.org/2000/svg"/></svg>
  html: <svg><g xmlns="http://www.w3.org/2000/svg"></g></svg>
"<svg xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><g\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><g/></svg>
  html: <svg xmlns="http://www.w3.org/1999/xhtml"><g></g></svg>
  attr xmlns ns='http://www.w3.org/2000/xmlns/'
"<svg><g xmlns=\"urn:y\"><rect\/><\/g><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><g><rect/></g></svg>
"<svg><g xmlns=\"\"\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><g/></svg>
"<math><mi xmlns=\"urn:q\"\/><\/math>"
  xml: <math xmlns="http://www.w3.org/1998/Math/MathML"><mi/></math>
"<svg xmlns=\"urn:x\" xmlns:xlink=\"http:\/\/www.w3.org\/1999\/xlink\"><a xlink:href=\"u\"\/><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"><a xlink:href="u"/></svg>
"<svg><foreignObject><div xmlns=\"urn:d\"\/><\/foreignObject><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><foreignObject><div xmlns="http://www.w3.org/1999/xhtml" xmlns="urn:d"></div></foreignObject></svg>
"<svg><g xmlns:xlink=\"urn:o\"><a xlink:href=\"v\"\/><\/g><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><g xmlns:xlink="urn:o"><a xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="v"/></g></svg>
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<!DOCTYPE html>
<html xmlns="http://www.w3.org/1999/xhtml"><head></head><body><svg xmlns="http://www.w3.org/2000/svg"/></body></html>
