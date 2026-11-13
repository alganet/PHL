--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
appendChild/insertBefore/replaceChild on a modern document keep php's document-child rules
--DESCRIPTION--
php 8.4's tree runs the WHATWG pre-insertion (and replace) validity on its
three single-node doors as well as on append()/prepend()/replaceChildren():
no text under a document, one element, one doctype, the doctype before the
element. Here only the variadic doors asked, so `$doc->appendChild()` took a
second root or a text node in silence. php's pre-insert also adopts nothing:
a doctype a DOMImplementation made belongs to no document and is Wrong
Document there (replaceChild alone still adopts it). DOMDocument keeps
accepting all of it.
--FILE--
<?php
function t($label, $f) { try { $r = $f(); echo "$label: ok ", is_string($r) ? $r : '', "\n"; } catch (Throwable $e) { echo "$label: ", get_class($e), " ", $e->getMessage(), " code=", $e->getCode(), "\n"; } }
function dt($d) { $s = Dom\XMLDocument::createFromString('<!DOCTYPE q><q/>'); return $d->importNode($s->doctype); }
foreach (['Dom\XMLDocument', 'Dom\HTMLDocument'] as $c) {
  echo "== $c\n";
  $mk = fn() => $c::createEmpty();
  $sx = fn($d) => $c == 'Dom\XMLDocument' ? $d->saveXml() : $d->saveHtml();
  t('2 elems append', function() use ($mk) { $d = $mk(); $d->appendChild($d->createElement('a')); $d->appendChild($d->createElement('b')); });
  t('2 elems insertBefore', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->insertBefore($d->createElement('b'), $a); });
  t('text into doc', function() use ($mk) { $d = $mk(); $d->appendChild($d->createTextNode('x')); });
  t('frag 2 elems', function() use ($mk) { $d = $mk(); $f = $d->createDocumentFragment(); $f->appendChild($d->createElement('a')); $f->appendChild($d->createElement('b')); $d->appendChild($f); });
  t('frag text', function() use ($mk) { $d = $mk(); $f = $d->createDocumentFragment(); $f->appendChild($d->createTextNode('t')); $d->appendChild($f); });
  t('frag elem when has elem', function() use ($mk) { $d = $mk(); $d->appendChild($d->createElement('a')); $f = $d->createDocumentFragment(); $f->appendChild($d->createElement('b')); $d->appendChild($f); });
  t('replaceChild elem', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->replaceChild($d->createElement('b'), $a); });
  t('replaceChild comment w/ elem', function() use ($mk) { $d = $mk(); $d->appendChild($d->createElement('a')); $c = $d->appendChild($d->createComment('c')); $d->replaceChild($d->createElement('b'), $c); });
  t('re-append root', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->appendChild($a); });
  t('re-insert root before comment', function() use ($mk, $sx) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $c = $d->appendChild($d->createComment('c')); $d->insertBefore($a, $c); return $sx($d); });
  t('imported doctype append', function() use ($mk, $sx) { $d = $mk(); $d->appendChild(dt($d)); $d->appendChild($d->createElement('a')); return $sx($d); });
  t('elem before doctype', function() use ($mk) { $d = $mk(); $t = $d->appendChild(dt($d)); $d->insertBefore($d->createElement('a'), $t); });
  t('elem before comment before doctype', function() use ($mk) { $d = $mk(); $c = $d->appendChild($d->createComment('c')); $d->appendChild(dt($d)); $d->insertBefore($d->createElement('a'), $c); });
  t('doctype after elem via insertBefore null', function() use ($mk) { $d = $mk(); $d->appendChild($d->createElement('a')); $d->insertBefore(dt($d), null); });
  t('doctype before elem', function() use ($mk, $sx) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->insertBefore(dt($d), $a); return $sx($d); });
  t('second doctype insertBefore', function() use ($mk) { $d = $mk(); $a = $d->appendChild(dt($d)); $d->insertBefore(dt($d), $a); });
  t('replace doctype w doctype', function() use ($mk, $sx) { $d = $mk(); $t = $d->appendChild(dt($d)); $d->replaceChild(dt($d), $t); return $sx($d); });
  t('replace comment w doctype', function() use ($mk) { $d = $mk(); $c = $d->appendChild($d->createComment('c')); $d->replaceChild(dt($d), $c); });
  t('replace comment w elem, rootless', function() use ($mk) { $d = $mk(); $c = $d->appendChild($d->createComment('c')); $d->replaceChild($d->createElement('a'), $c); });
  t('replace root w frag 1 elem', function() use ($mk, $sx) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $f = $d->createDocumentFragment(); $f->append($d->createComment('x'), $d->createElement('b')); $d->replaceChild($f, $a); return $sx($d); });
  t('replace comment w frag elem', function() use ($mk) { $d = $mk(); $d->appendChild($d->createElement('a')); $c = $d->appendChild($d->createComment('c')); $f = $d->createDocumentFragment(); $f->append($d->createElement('b')); $d->replaceChild($f, $c); });
  t('replace root w text', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->replaceChild($d->createTextNode('t'), $a); });
  t('replace root w cdata', function() use ($mk, $c) { if ($c != 'Dom\XMLDocument') return 'skip'; $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->replaceChild($d->createCDATASection('t'), $a); });
  t('comment+PI into doc', function() use ($mk, $sx) { $d = $mk(); $d->appendChild($d->createComment('c')); $d->appendChild($d->createProcessingInstruction('p', 'v')); $d->appendChild($d->createElement('a')); return $sx($d); });
  t('other doc elem', function() use ($mk) { $d = $mk(); $o = $mk(); $d->appendChild($o->createElement('a')); });
  t('elem gets text', function() use ($mk, $sx) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $a->appendChild($d->createTextNode('t')); $a->insertBefore($d->createTextNode('u'), $a->firstChild); return $sx($d); });
  t('frag gets text', function() use ($mk) { $d = $mk(); $f = $d->createDocumentFragment(); $f->appendChild($d->createTextNode('t')); $f->appendChild($d->createElement('a')); $f->appendChild($d->createElement('b')); return (string)$f->childNodes->length; });
  t('doctype into frag', function() use ($mk) { $d = $mk(); $f = $d->createDocumentFragment(); $f->appendChild(dt($d)); });
  t('doctype into elem insertBefore', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $a->insertBefore(dt($d), null); });
  t('replace in elem w doctype', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $b = $a->appendChild($d->createElement('b')); $a->replaceChild(dt($d), $b); });
  t('impl doctype insertBefore', function() use ($mk) { $d = $mk(); $d->insertBefore($d->implementation->createDocumentType('x','',''), null); });
  t('impl doctype replaceChild', function() use ($mk, $sx) { $d = $mk(); $c = $d->appendChild($d->createComment('c')); $d->replaceChild($d->implementation->createDocumentType('x','',''), $c); return $sx($d); });
  t('impl doctype into elem', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $a->appendChild($d->implementation->createDocumentType('x','','')); });
  t('elem insertBefore self in doc', function() use ($mk) { $d = $mk(); $a = $d->appendChild($d->createElement('a')); $d->insertBefore($a, $a); });
  t('empty frag into doc', function() use ($mk) { $d = $mk(); $d->appendChild($d->createElement('a')); $d->appendChild($d->createDocumentFragment()); });
}
$l = new DOMDocument; $l->appendChild($l->createElement("a")); $l->appendChild($l->createElement("b")); $l->appendChild($l->createTextNode("x")); echo $l->saveXML();

--EXPECT--
== Dom\XMLDocument
2 elems append: DOMException Cannot have more than one element child in a document code=3
2 elems insertBefore: DOMException Cannot have more than one element child in a document code=3
text into doc: DOMException Cannot insert text as a child of a document code=3
frag 2 elems: DOMException Cannot have more than one element child in a document code=3
frag text: DOMException Cannot insert text as a child of a document code=3
frag elem when has elem: DOMException Cannot have more than one element child in a document code=3
replaceChild elem: ok 
replaceChild comment w/ elem: DOMException Cannot have more than one element child in a document code=3
re-append root: DOMException Cannot have more than one element child in a document code=3
re-insert root before comment: DOMException Cannot have more than one element child in a document code=3
imported doctype append: ok <?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE q>
<a/>
elem before doctype: DOMException Document types must be the first child in a document code=3
elem before comment before doctype: DOMException Document types must be the first child in a document code=3
doctype after elem via insertBefore null: DOMException Document types must be the first child in a document code=3
doctype before elem: ok <?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE q>
<a/>
second doctype insertBefore: DOMException Cannot have more than one document type code=3
replace doctype w doctype: ok <?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE q>

replace comment w doctype: DOMException Document types must be the first child in a document code=3
replace comment w elem, rootless: DOMException Cannot have more than one element child in a document code=3
replace root w frag 1 elem: ok <?xml version="1.0" encoding="UTF-8"?>
<!--x--><b/>
replace comment w frag elem: DOMException Cannot have more than one element child in a document code=3
replace root w text: DOMException Cannot insert text as a child of a document code=3
replace root w cdata: DOMException Cannot insert text as a child of a document code=3
comment+PI into doc: ok <?xml version="1.0" encoding="UTF-8"?>
<!--c--><?p v?><a/>
other doc elem: DOMException Wrong Document Error code=4
elem gets text: ok <?xml version="1.0" encoding="UTF-8"?>
<a>ut</a>
frag gets text: ok 3
doctype into frag: DOMException Cannot insert a document type into anything other than a document code=3
doctype into elem insertBefore: DOMException Cannot insert a document type into anything other than a document code=3
replace in elem w doctype: DOMException Cannot insert a document type into anything other than a document code=3
impl doctype insertBefore: DOMException Wrong Document Error code=4
impl doctype replaceChild: DOMException Document types must be the first child in a document code=3
impl doctype into elem: DOMException Wrong Document Error code=4
elem insertBefore self in doc: DOMException Cannot have more than one element child in a document code=3
empty frag into doc: ok 
== Dom\HTMLDocument
2 elems append: DOMException Cannot have more than one element child in a document code=3
2 elems insertBefore: DOMException Cannot have more than one element child in a document code=3
text into doc: DOMException Cannot insert text as a child of a document code=3
frag 2 elems: DOMException Cannot have more than one element child in a document code=3
frag text: DOMException Cannot insert text as a child of a document code=3
frag elem when has elem: DOMException Cannot have more than one element child in a document code=3
replaceChild elem: ok 
replaceChild comment w/ elem: DOMException Cannot have more than one element child in a document code=3
re-append root: DOMException Cannot have more than one element child in a document code=3
re-insert root before comment: DOMException Cannot have more than one element child in a document code=3
imported doctype append: ok <!DOCTYPE q><a></a>
elem before doctype: DOMException Document types must be the first child in a document code=3
elem before comment before doctype: DOMException Document types must be the first child in a document code=3
doctype after elem via insertBefore null: DOMException Document types must be the first child in a document code=3
doctype before elem: ok <!DOCTYPE q><a></a>
second doctype insertBefore: DOMException Cannot have more than one document type code=3
replace doctype w doctype: ok <!DOCTYPE q>
replace comment w doctype: DOMException Document types must be the first child in a document code=3
replace comment w elem, rootless: DOMException Cannot have more than one element child in a document code=3
replace root w frag 1 elem: ok <!--x--><b></b>
replace comment w frag elem: DOMException Cannot have more than one element child in a document code=3
replace root w text: DOMException Cannot insert text as a child of a document code=3
replace root w cdata: ok skip
comment+PI into doc: ok <!--c--><?p v><a></a>
other doc elem: DOMException Wrong Document Error code=4
elem gets text: ok <a>ut</a>
frag gets text: ok 3
doctype into frag: DOMException Cannot insert a document type into anything other than a document code=3
doctype into elem insertBefore: DOMException Cannot insert a document type into anything other than a document code=3
replace in elem w doctype: DOMException Cannot insert a document type into anything other than a document code=3
impl doctype insertBefore: DOMException Wrong Document Error code=4
impl doctype replaceChild: DOMException Document types must be the first child in a document code=3
impl doctype into elem: DOMException Wrong Document Error code=4
elem insertBefore self in doc: DOMException Cannot have more than one element child in a document code=3
empty frag into doc: ok 
<?xml version="1.0"?>
<a/>
<b/>
x
