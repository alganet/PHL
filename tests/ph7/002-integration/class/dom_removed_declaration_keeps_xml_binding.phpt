--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Removing a namespace declaration keeps the document's built-in xml binding
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<box><lid xmlns:s="urn:s"><s:hinge s:side="left"/></lid></box>');
$lid = $doc->documentElement->firstElementChild;

// the first declaration ever removed from this document, by its URI
$lid->removeAttributeNS('urn:s', 's');
echo $doc->saveXML($doc->documentElement), "\n";

$xpath = new DOMXPath($doc);
foreach ($xpath->query('/box/lid/namespace::*') as $ns) {
    echo $ns->nodeName, ' = ', $ns->namespaceURI, "\n";
}
// the xml prefix still names the xml namespace
$hinge = $lid->firstElementChild;
var_dump($hinge->lookupNamespaceURI('xml'));
$hinge->setAttributeNS('http://www.w3.org/XML/1998/namespace', 'xml:lang', 'en');
echo $doc->saveXML($hinge), "\n";
?>
--EXPECT--
<box><lid><hinge side="left"/></lid></box>
xmlns:xml = http://www.w3.org/XML/1998/namespace
string(36) "http://www.w3.org/XML/1998/namespace"
<hinge side="left" xml:lang="en"/>
