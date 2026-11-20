--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOMNameSpaceNode is made after the wrapper of the element that declares it
--FILE--
<?php
$doc = new DOMDocument; $doc->loadXML('<test/>');
echo spl_object_id($doc), "\n";
$xpath = new DOMXPath($doc); echo spl_object_id($xpath), "\n";
$nodes = $xpath->query('//namespace::*'); echo spl_object_id($nodes), " len=", $nodes->length, "\n";
$n = $nodes->item(0); echo spl_object_id($n), " ", get_class($n), "\n";
$n2 = $nodes->item(0); echo spl_object_id($n2), " same=", var_export($n === $n2, true), "\n";
$e = $doc->documentElement; echo spl_object_id($e), "\n";
$d2 = new DOMDocument; $d2->loadXML('<r xmlns:x="urn:x"><c/></r>');
$c = $d2->documentElement->firstChild;
echo spl_object_id($c), "\n";
$ns = $d2->documentElement->getAttributeNode('xmlns:x');
echo get_class($ns), " ", spl_object_id($ns), " owner=", spl_object_id($d2->documentElement), "\n";
var_dump($ns);
--EXPECT--
1
2
5 len=1
4 DOMNameSpaceNode
4 same=true
3
8
DOMNameSpaceNode 9 owner=7
object(DOMNameSpaceNode)#9 (10) {
  ["nodeName"]=>
  string(7) "xmlns:x"
  ["nodeValue"]=>
  string(5) "urn:x"
  ["nodeType"]=>
  int(18)
  ["prefix"]=>
  string(1) "x"
  ["localName"]=>
  string(1) "x"
  ["namespaceURI"]=>
  string(5) "urn:x"
  ["isConnected"]=>
  bool(true)
  ["ownerDocument"]=>
  string(22) "(object value omitted)"
  ["parentNode"]=>
  string(22) "(object value omitted)"
  ["parentElement"]=>
  string(22) "(object value omitted)"
}
