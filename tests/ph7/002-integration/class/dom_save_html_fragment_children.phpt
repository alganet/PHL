--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
saveHTML() of a document fragment writes the fragment's children
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
var_dump($doc->saveHTML($doc->createDocumentFragment()));

$frag = $doc->createDocumentFragment();
$list = $doc->createElement('ul');
$list->appendChild($doc->createElement('li', 'tea'));
$frag->appendChild($list);
$frag->appendChild($doc->createTextNode('and '));
$frag->appendChild($doc->createElement('br'));
$frag->appendChild($doc->createComment('end'));
var_dump($doc->saveHTML($frag));

// the same with formatOutput, and from a loadHTML document
$page = new DOMDocument();
$page->loadHTML('<p>x</p>');
$page->formatOutput = true;
$frag = $page->createDocumentFragment();
$frag->appendChild($page->createElement('hr'));
$frag->appendChild($page->createElement('p', 'y'));
var_dump($page->saveHTML($frag));
?>
--EXPECT--
string(0) ""
string(39) "<ul><li>tea</li></ul>and <br><!--end-->"
string(12) "<hr><p>y</p>"
