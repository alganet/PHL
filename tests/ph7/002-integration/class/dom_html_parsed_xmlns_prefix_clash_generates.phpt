--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute whose prefix a parsed xmlns:p on its element binds elsewhere is written under a generated prefix
--FILE--
<?php
foreach (['<svg xmlns:xlink="urn:wrong" xlink:href="h"/>', '<svg xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="h"/>', '<svg xmlns:xlink="urn:w" xlink:href="h" xlink:title="t"/>', '<svg><a xmlns:xlink="urn:w" xlink:href="h"><b xlink:href="i"/></a></svg>', '<math xmlns:xlink="urn:z" xlink:href="m"/>', '<svg xmlns:xml="urn:x" xml:lang="en"/>'] as $s) {
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s, LIBXML_NOERROR);
  echo json_encode($s), "\n  xml: ", $d->saveXml($d->body->firstChild), "\n";
}
--EXPECT--
"<svg xmlns:xlink=\"urn:wrong\" xlink:href=\"h\"\/>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="urn:wrong" xmlns:ns1="http://www.w3.org/1999/xlink" ns1:href="h"/>
"<svg xmlns:xlink=\"http:\/\/www.w3.org\/1999\/xlink\" xlink:href=\"h\"\/>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" xlink:href="h"/>
"<svg xmlns:xlink=\"urn:w\" xlink:href=\"h\" xlink:title=\"t\"\/>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="urn:w" xmlns:ns1="http://www.w3.org/1999/xlink" ns1:href="h" ns1:title="t"/>
"<svg><a xmlns:xlink=\"urn:w\" xlink:href=\"h\"><b xlink:href=\"i\"\/><\/a><\/svg>"
  xml: <svg xmlns="http://www.w3.org/2000/svg"><a xmlns:xlink="urn:w" xmlns:ns1="http://www.w3.org/1999/xlink" ns1:href="h"/></svg>
"<math xmlns:xlink=\"urn:z\" xlink:href=\"m\"\/>"
  xml: <math xmlns="http://www.w3.org/1998/Math/MathML" xmlns:xlink="urn:z" xmlns:ns1="http://www.w3.org/1999/xlink" ns1:href="m"/>
"<svg xmlns:xml=\"urn:x\" xml:lang=\"en\"\/>"
  xml: <svg xmlns="http://www.w3.org/2000/svg" xmlns:xml="urn:x" xml:lang="en"/>
