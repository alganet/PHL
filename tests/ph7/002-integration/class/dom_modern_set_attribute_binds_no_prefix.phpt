--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Modern setAttribute and toggleAttribute make a no-namespace attribute named by the whole qualified name
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r xmlns:x="urn:x"/>'); $e = $d->documentElement;
foreach (['xml:id', 'xml:lang', 'xml:space', 'x:y', 'xmlns:z', 'XML:id', 'xml:'] as $n) {
  try { $e->setAttribute($n, 'v'); $a = $e->getAttributeNode($n); echo "$n: ns=", var_export($a?->namespaceURI, true), " prefix=", var_export($a?->prefix, true), " local=", var_export($a?->localName, true), " name=", var_export($a?->name, true), "\n"; } catch (Throwable $t) { echo "$n: ", get_class($t), ": ", $t->getMessage(), "\n"; }
}
echo $d->saveXml($e), "\n";
var_dump($e->getAttributeNS('http://www.w3.org/XML/1998/namespace', 'lang'), $e->hasAttribute('xml:lang'));
$e->toggleAttribute('xml:base'); echo $d->saveXml($e), "\n";
$h = Dom\HTMLDocument::createEmpty(); $he = $h->appendChild($h->createElement('p')); $he->setAttribute('xml:lang', 'en'); echo var_export($he->getAttributeNode('xml:lang')->namespaceURI, true), " ", $h->saveHtml($he), "\n";
foreach (['modern' => Dom\XMLDocument::createEmpty(), 'legacy' => new DOMDocument] as $fam => $d) {
  $e = $d->appendChild($d->createElement('test'));
  $e->setAttribute("xml:id", "1");
  echo "$fam attr: ", var_export($e->getAttribute('xml:id'), true), " ns=", var_export($e->getAttributeNode('xml:id')?->namespaceURI, true), "\n";
  foreach (['xml:id', 'id'] as $n) {
    try { $e->setIdAttribute($n, true); echo "$fam setIdAttribute($n) ok\n"; } catch (Throwable $t) { echo "$fam setIdAttribute($n) ", get_class($t), ": ", $t->getMessage(), "\n"; }
  }
  try { $e->setIdAttributeNS('http://www.w3.org/XML/1998/namespace', 'id', true); echo "$fam NS ok\n"; } catch (Throwable $t) { echo "$fam NS ", get_class($t), ": ", $t->getMessage(), "\n"; }
  echo $d->saveXML($e), "\n";
}
--EXPECT--
xml:id: ns=NULL prefix=NULL local='xml:id' name='xml:id'
xml:lang: ns=NULL prefix=NULL local='xml:lang' name='xml:lang'
xml:space: ns=NULL prefix=NULL local='xml:space' name='xml:space'
x:y: ns=NULL prefix=NULL local='x:y' name='x:y'
xmlns:z: ns=NULL prefix=NULL local='xmlns:z' name='xmlns:z'
XML:id: ns=NULL prefix=NULL local='XML:id' name='XML:id'
xml:: ns=NULL prefix=NULL local='xml:' name='xml:'
<r xmlns:x="urn:x" xml:id="v" xml:lang="v" xml:space="v" x:y="v" xmlns:z="v" XML:id="v" xml:="v"/>
NULL
bool(true)
<r xmlns:x="urn:x" xml:id="v" xml:lang="v" xml:space="v" x:y="v" xmlns:z="v" XML:id="v" xml:="v" xml:base=""/>
NULL <p xml:lang="en"></p>
modern attr: '1' ns=NULL
modern setIdAttribute(xml:id) ok
modern setIdAttribute(id) DOMException: Not Found Error
modern NS DOMException: Not Found Error
<test xml:id="1"/>
legacy attr: '1' ns='http://www.w3.org/XML/1998/namespace'
legacy setIdAttribute(xml:id) DOMException: Not Found Error
legacy setIdAttribute(id) DOMException: Not Found Error
legacy NS ok
<test xml:id="1"/>
