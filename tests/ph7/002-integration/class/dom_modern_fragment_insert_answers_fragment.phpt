--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Inserting a fragment into php 8.4's tree answers the fragment, empty or not
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$doc = Dom\XMLDocument::createFromString('<shelf><book/></shelf>');
$shelf = $doc->documentElement;
$book = $shelf->firstChild;

$filled = $doc->createDocumentFragment();
$filled->append('intro', $doc->createElement('map'));
$out = $shelf->insertBefore($filled, $book);
var_dump($out === $filled, $filled->childNodes->length);

$filled = $doc->createDocumentFragment();
$filled->append($doc->createElement('index'));
var_dump($shelf->appendChild($filled) === $filled);

// an empty one is no warning here, only the same answer
$empty = $doc->createDocumentFragment();
var_dump($shelf->insertBefore($empty, $book) === $empty);
var_dump($shelf->appendChild($empty) === $empty);

// ...and a reference that is not a child is still refused
try {
    $shelf->insertBefore($doc->createDocumentFragment(), $shelf);
} catch (DOMException $e) {
    echo $e->getMessage(), "\n";
}
echo $doc->saveXml($shelf), "\n";

// the 2004 tree keeps its own answers: the first node moved, and the warning
$old = new DOMDocument();
$old->loadXML('<shelf><book/></shelf>');
$frag = $old->createDocumentFragment();
$frag->appendXML('intro<map/>');
var_dump($old->documentElement->appendChild($frag)->nodeName);
var_dump($old->documentElement->appendChild($old->createDocumentFragment()));
?>
--EXPECTF--
bool(true)
int(0)
bool(true)
bool(true)
bool(true)
Not Found Error
<shelf>intro<map/><book/><index/></shelf>
string(5) "#text"

Warning: DOMNode::appendChild(): Document Fragment is empty in %s on line 34
bool(false)
