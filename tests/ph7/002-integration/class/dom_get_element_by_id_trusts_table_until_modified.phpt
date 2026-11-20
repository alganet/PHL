--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getElementById() trusts libxml's ID table until the document is first modified
--FILE--
<?php
$src = '<!DOCTYPE r [<!ATTLIST e id ID #IMPLIED>]><r><e id="x"/><t>txt</t></r>';
function imp($d) { $a = new DOMDocument; $a->loadXML('<!DOCTYPE r [<!ATTLIST e id ID #IMPLIED>]><r><e id="y"/></r>'); return $d->importNode($a->documentElement->firstChild, true); }
function q($l, $d) { echo str_pad($l, 28), var_export($d->getElementById('y')?->nodeName, true), "\n"; }
$cases = [
 'fresh' => fn($d) => null,
 'appendChild' => fn($d) => $d->documentElement->appendChild($d->createElement('z')),
 'append' => fn($d) => $d->documentElement->append('t'),
 'setAttribute' => fn($d) => $d->documentElement->setAttribute('k','v'),
 'removeAttribute' => fn($d) => $d->documentElement->removeAttribute('nope'),
 'toggle add' => fn($d) => $d->documentElement->toggleAttribute('k'),
 'nodeValue' => fn($d) => $d->documentElement->lastChild->nodeValue = 'q',
 'textContent' => fn($d) => $d->documentElement->lastChild->textContent = 'q',
 'appendData' => fn($d) => $d->documentElement->lastChild->firstChild->appendData('q'),
 'data' => fn($d) => $d->documentElement->lastChild->firstChild->data = 'q',
 'id prop' => fn($d) => $d->documentElement->id = 'w',
 'className' => fn($d) => $d->documentElement->className = 'w',
 'normalize' => fn($d) => $d->normalize(),
 'cloneNode' => fn($d) => $d->documentElement->cloneNode(true),
 'createElement' => fn($d) => $d->createElement('k'),
 'remove()' => fn($d) => $d->documentElement->lastChild->remove(),
 'attr value' => fn($d) => $d->documentElement->firstChild->getAttributeNode('id')->value = 'x',
 'adoptNode' => fn($d) => $d->adoptNode((new DOMDocument)->createElement('a')),
];
foreach ($cases as $name => $f) {
  $d = new DOMDocument; $d->loadXML($src); $i = imp($d); $f($d); q("legacy $name", $d);
  $d = new DOMDocument; $d->loadXML($src); $f($d); $i = imp($d); q("legacy imp-after $name", $d);
}
$d = new DOMDocument; $d->loadXML($src); $d->loadXML($src); $i = imp($d); q('double load', $d);
$d = new DOMDocument; $d->appendChild($d->createElement('r')); $i = imp($d); q('no load 1 mutation', $d);
$d = new DOMDocument; $d->appendChild($d->createElement('r')); $d->documentElement->appendChild($d->createElement('s')); $i = imp($d); q('no load 2 mutations', $d);
$d = (new DOMImplementation)->createDocument(null, 'r'); $i = imp($d); q('createDocument', $d);
$m = Dom\XMLDocument::createFromString('<!DOCTYPE r [<!ATTLIST e id ID #IMPLIED>]><r/>');
$a = Dom\XMLDocument::createFromString('<!DOCTYPE r [<!ATTLIST e id ID #IMPLIED>]><r><e id="y"/></r>');
$mi = $m->importNode($a->documentElement->firstChild, true); q('modern fresh', $m);
$m->documentElement->append('x'); q('modern after append', $m);
$h = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR); $hi = $h->importNode(Dom\HTMLDocument::createFromString('<i id="y"></i>', LIBXML_NOERROR)->body->firstChild, true); q('html import', $h);
--EXPECT--
legacy fresh                'e'
legacy imp-after fresh      'e'
legacy appendChild          NULL
legacy imp-after appendChildNULL
legacy append               NULL
legacy imp-after append     NULL
legacy setAttribute         'e'
legacy imp-after setAttribute'e'
legacy removeAttribute      'e'
legacy imp-after removeAttribute'e'
legacy toggle add           'e'
legacy imp-after toggle add 'e'
legacy nodeValue            NULL
legacy imp-after nodeValue  NULL
legacy textContent          NULL
legacy imp-after textContentNULL
legacy appendData           'e'
legacy imp-after appendData 'e'
legacy data                 'e'
legacy imp-after data       'e'
legacy id prop              NULL
legacy imp-after id prop    NULL
legacy className            NULL
legacy imp-after className  NULL
legacy normalize            'e'
legacy imp-after normalize  'e'
legacy cloneNode            'e'
legacy imp-after cloneNode  'e'
legacy createElement        'e'
legacy imp-after createElement'e'
legacy remove()             NULL
legacy imp-after remove()   NULL
legacy attr value           NULL
legacy imp-after attr value NULL
legacy adoptNode            NULL
legacy imp-after adoptNode  NULL
double load                 NULL
no load 1 mutation          'e'
no load 2 mutations         NULL
createDocument              'e'
modern fresh                NULL
modern after append         NULL
html import                 NULL
