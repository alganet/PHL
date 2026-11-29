--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modern notation answers textContent "" where the other DTD nodes answer null
--FILE--
<?php
$xml = '<!DOCTYPE r [<!ENTITY e "val"><!ENTITY x SYSTEM "u"><!NOTATION n SYSTEM "s">]><r>&e;</r>';
foreach (['modern' => Dom\XMLDocument::createFromString($xml), 'legacy' => (function($x) { $d = new DOMDocument; $d->loadXML($x); return $d; })($xml)] as $fam => $d) {
  $nodes = ['doctype' => $d->doctype, 'entity' => $d->doctype->entities->getNamedItem('e'), 'ext entity' => $d->doctype->entities->getNamedItem('x'), 'notation' => $d->doctype->notations->getNamedItem('n'), 'entref' => $d->documentElement->firstChild];
  foreach ($nodes as $l => $n) {
    $tc = var_export($n->textContent, true);
    // a legacy entity DECLARATION's textContent is '' on libxml 2.9 and its
    // replacement text on 2.13+; php answers per its build
    if ($fam === 'legacy' && $l === 'entity' && in_array($tc, ["''", "'val'"], true)) { $tc = "'' or 'val', per libxml"; }
    echo "$fam $l: tc=", $tc, " nv=", var_export($n->nodeValue, true), "\n";
  }
}
--EXPECT--
modern doctype: tc=NULL nv=NULL
modern entity: tc=NULL nv=NULL
modern ext entity: tc=NULL nv=NULL
modern notation: tc='' nv=NULL
modern entref: tc=NULL nv=NULL
legacy doctype: tc='' nv=NULL
legacy entity: tc='' or 'val', per libxml nv=NULL
legacy ext entity: tc='' nv=NULL
legacy notation: tc='' nv=NULL
legacy entref: tc='val' nv=NULL
