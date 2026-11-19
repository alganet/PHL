--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
cloneNode() of a Dom\HTMLDocument or Dom\XMLDocument answers a document of the same class, with its URL and character set, where the 2004 tree answers a plain DOMDocument even for a subclass
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
class MyDoc extends DOMDocument {}
foreach ([Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR), Dom\XMLDocument::createFromString('<r a="1"><c/></r>'), new MyDoc, new DOMDocument] as $d) {
    if ($d instanceof DOMDocument) $d->loadXML('<r><c/></r>');
    foreach ([false, true] as $deep) {
        $c = $d->cloneNode($deep);
        echo get_class($d), ' ', var_export($deep, true), ' -> ', get_class($c), ' ', var_export($c->documentElement?->nodeName, true), ' ', var_export($c->ownerDocument, true) === 'NULL' ? 'owner-null' : 'owner', "\n";
        if ($c instanceof Dom\Document) { var_dump($c->URL === $d->URL, $c->characterSet); try { $c->appendChild($c->createElement("z")); echo get_class($c->lastChild), "\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
    }
}
--EXPECT--
Dom\HTMLDocument false -> Dom\HTMLDocument NULL owner-null
bool(true)
string(5) "UTF-8"
Dom\HTMLElement
Dom\HTMLDocument true -> Dom\HTMLDocument 'HTML' owner-null
bool(true)
string(5) "UTF-8"
DOMException: Cannot have more than one element child in a document
Dom\XMLDocument false -> Dom\XMLDocument NULL owner-null
bool(true)
string(5) "UTF-8"
Dom\Element
Dom\XMLDocument true -> Dom\XMLDocument 'r' owner-null
bool(true)
string(5) "UTF-8"
DOMException: Cannot have more than one element child in a document
MyDoc false -> DOMDocument NULL owner-null
MyDoc true -> DOMDocument 'r' owner-null
DOMDocument false -> DOMDocument NULL owner-null
DOMDocument true -> DOMDocument 'r' owner-null
