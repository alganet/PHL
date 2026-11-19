--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a DOMNameSpaceNode on a declaration inside an xi:include keeps answering its prefix and URI after xinclude() frees that declaration, with no parent, and one on a surviving element keeps its parent
--SKIPIF--
<?php
if (!class_exists('DOMXPath')) {
    die("skip this build has no DOMXPath\n");
}
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<root xmlns:xi="http://www.w3.org/2001/XInclude" xmlns:top="urn:top"><xi:include href="nope" xmlns:local="urn:test"><xi:fallback><f/></xi:fallback></xi:include></root>');
$xp = new DOMXPath($doc);
$xp->registerNamespace('xi', 'http://www.w3.org/2001/XInclude');
$rootNs = iterator_to_array($xp->query('/root/namespace::*'));
$xi = $xp->query('//xi:include')->item(0);
$ns = $xp->query('namespace::local', $xi)->item(0);
$live = clone $ns;
echo "before: ", $ns->nodeName, ' ', $ns->namespaceURI, ' ', $live->parentNode->nodeName, "\n";
var_dump(@$doc->xinclude());
$clone = clone $ns;
foreach ([$clone] as $n) { /* php segfaults reading the pre-xinclude objects themselves */
    var_dump($n->nodeName, $n->nodeValue, $n->prefix, $n->localName, $n->parentNode, $n->parentElement, $n->isConnected);
}
foreach ($rootNs as $n) echo $n->nodeName, ' parent=', var_export($n->parentNode?->nodeName, true), "\n";
echo $doc->saveXML();
--EXPECT--
before: xmlns:local urn:test xi:include
int(1)
string(11) "xmlns:local"
string(8) "urn:test"
string(5) "local"
string(5) "local"
NULL
NULL
bool(false)
xmlns:xml parent='root'
xmlns:top parent='root'
xmlns:xi parent='root'
<?xml version="1.0"?>
<root xmlns:xi="http://www.w3.org/2001/XInclude" xmlns:top="urn:top"><f/></root>
