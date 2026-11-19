--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getElementById() answers the first element in tree order carrying the ID
--DESCRIPTION--
Once a document is modified php stops trusting libxml's ID table, which
keeps an ID under the value it was registered with, and walks the tree for
the FIRST element with an ID-typed attribute of that value. So an element
whose id was changed to one another element already holds is found when it
comes first. A freshly parsed document's table already answers the first.
--FILE--
<?php
function n($e) { return $e ? $e->nodeName . ($e->getAttribute('k') ?: '') : 'NULL'; }
$dom = Dom\XMLDocument::createFromString('<root><a xml:id="x"/><b xml:id="y"/></root>');
$dom->getElementById('x')->getAttributeNode('xml:id')->value = 'y';
echo "xml:id x->y: x=", n($dom->getElementById('x')), " y=", n($dom->getElementById('y')), "\n";
$h = Dom\HTMLDocument::createFromString('<p id="x" k="1"></p><p id="y" k="2"></p><p id="z" k="3"></p>', LIBXML_NOERROR);
$h->getElementById('z')->setAttribute('id', 'x');
echo "html z->x: x=", n($h->getElementById('x')), "\n";
$h->getElementById('x')->remove();
echo "html after removing first x: x=", n($h->getElementById('x')), "\n";
$d = new DOMDocument;
$d->loadXML('<r><e a="1" k="1"/><e a="2" k="2"/></r>');
$es = $d->getElementsByTagName('e');
$es[1]->setIdAttribute('a', true);
$es[0]->setIdAttribute('a', true);
$es[0]->setAttribute('a', '2');
echo "legacy setIdAttribute: 2=", n($d->getElementById('2')), " 1=", n($d->getElementById('1')), "\n";
$p = Dom\HTMLDocument::createFromString('<i id="d" k="1"></i><i id="d" k="2"></i>', LIBXML_NOERROR);
echo "parsed duplicates: d=", n($p->getElementById('d')), "\n";

--EXPECT--
xml:id x->y: x=NULL y=a
html z->x: x=P1
html after removing first x: x=P3
legacy setIdAttribute: 2=e1 1=NULL
parsed duplicates: d=I1
