--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
an xmlns attribute keeps its place among the attributes in the HTML serializer and in what the HTML parser builds, and one the parser cannot take for the element's binding stays an attribute in the xmlns namespace
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$doc = Dom\HTMLDocument::createFromString('<svg id="s" xlink:href="#a" xmlns:xlink="urn:x" xmlns="urn:o"><rect/></svg><svg id="t" xmlns:xlink="http://www.w3.org/1999/xlink" xmlns="http://www.w3.org/2000/svg"/>', LIBXML_NOERROR);
foreach (['s', 't'] as $id) {
    $s = $doc->getElementById($id);
    foreach ($s->attributes as $a) echo $a->name, ' ', var_export($a->prefix, true), ' ', $a->localName, ' => ', var_export($a->namespaceURI, true), ' = ', $a->value, "\n";
    var_dump($s->getAttribute('xmlns:xlink'), $s->getAttributeNS('http://www.w3.org/2000/xmlns/', 'xlink'), $s->hasAttribute('xmlns'), $s->lookupNamespaceURI('xlink'));
    echo $s->outerHTML, "\n";
    if ($id === "t") echo $doc->saveXml($s), "\n";
}
$dom = Dom\HTMLDocument::createEmpty();
$root = $dom->appendChild($dom->createElement("root"));
$root->setAttributeNodeNS($dom->createAttributeNS("http://php.net", "x:foo"));
$root->setAttributeNodeNS($dom->createAttributeNS("http://www.w3.org/XML/1998/namespace", "y:id"));
$root->setAttributeNodeNS($dom->createAttributeNS("http://www.w3.org/2000/xmlns/", "xmlns"));
$root->setAttributeNodeNS($dom->createAttributeNS("http://www.w3.org/2000/xmlns/", "xmlns:f"));
$root->setAttributeNodeNS($dom->createAttributeNS("http://www.w3.org/1999/xlink", "z:f"));
echo $dom->saveHtml(), "\n";
--EXPECT--
id NULL id => NULL = s
xlink:href 'xlink' href => 'http://www.w3.org/1999/xlink' = #a
xmlns:xlink 'xmlns' xlink => 'http://www.w3.org/2000/xmlns/' = urn:x
xmlns NULL xmlns => 'http://www.w3.org/2000/xmlns/' = urn:o
string(5) "urn:x"
string(5) "urn:x"
bool(true)
string(5) "urn:x"
<svg id="s" xlink:href="#a" xmlns:xlink="urn:x" xmlns="urn:o"><rect></rect></svg>
id NULL id => NULL = t
xmlns:xlink 'xmlns' xlink => 'http://www.w3.org/2000/xmlns/' = http://www.w3.org/1999/xlink
xmlns NULL xmlns => 'http://www.w3.org/2000/xmlns/' = http://www.w3.org/2000/svg
string(28) "http://www.w3.org/1999/xlink"
string(28) "http://www.w3.org/1999/xlink"
bool(true)
string(28) "http://www.w3.org/1999/xlink"
<svg id="t" xmlns:xlink="http://www.w3.org/1999/xlink" xmlns="http://www.w3.org/2000/svg"></svg>
<svg id="t" xmlns:xlink="http://www.w3.org/1999/xlink" xmlns="http://www.w3.org/2000/svg"/>
<root x:foo="" xml:id="" xmlns="" xmlns:f="" xlink:f=""></root>
