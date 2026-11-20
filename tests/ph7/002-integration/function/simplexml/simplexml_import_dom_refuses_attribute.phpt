--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
simplexml_import_dom() imports an element or a document and refuses every other node, an attribute included
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
$d = new DOMDocument(); $d->loadXML('<r a="1">t<!--c--><?p d?><![CDATA[x]]></r>');
$r = $d->documentElement;
foreach ([$r->getAttributeNode('a'), $r->firstChild, $r->childNodes->item(1), $r->childNodes->item(2), $r->childNodes->item(3), $d->createDocumentFragment(), $d->createElement('det')] as $n) {
  $s = simplexml_import_dom($n); echo get_class($n), ' -> ', var_export($s === null ? null : $s->getName(), true), "\n";
}
$m = Dom\XMLDocument::createFromString('<r a="1">t</r>');
foreach ([$m->documentElement->firstChild, $m->createElement('det')] as $n) { $s = simplexml_import_dom($n); echo get_class($n), ' -> ', var_export($s === null ? null : $s->getName(), true), "\n"; }
--EXPECTF--

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 5
DOMAttr -> NULL

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 5
DOMText -> NULL

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 5
DOMComment -> NULL

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 5
DOMProcessingInstruction -> NULL

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 5
DOMCdataSection -> NULL

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 5
DOMDocumentFragment -> NULL
DOMElement -> 'det'

Warning: simplexml_import_dom(): Invalid Nodetype to import in %s on line 8
Dom\Text -> NULL
Dom\Element -> 'det'
