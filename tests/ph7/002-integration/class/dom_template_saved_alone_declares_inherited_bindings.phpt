--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A template saved on its own declares the bindings its content inherits from above it
--FILE--
<?php
/* A template's content is written inside the template, so the bindings it
 * leans on from ABOVE the template must be declared when the template is the
 * node being saved: `<j/>` alone reads back in no namespace at all. The
 * whole-document save and a save of the template's parent already carried
 * the declaration on an ancestor the bytes include. */
$X = 'http://www.w3.org/1999/xhtml';
$cases = [
	['<r xmlns="urn:r" xmlns:h="' . $X . '"><h:template/></r>', '<j/>'],
	['<r xmlns:p="urn:p" xmlns:h="' . $X . '"><h:template/></r>', '<p:j p:a="1"/>'],
	['<r xmlns:p="urn:p" xmlns="' . $X . '"><template/></r>', '<p:j><k xmlns="urn:k"/></p:j>'],
	['<r xmlns:p="urn:p" xmlns="' . $X . '"><template/></r>', '<j xmlns:p="urn:other" p:x="1"/>'],
	['<r xmlns="urn:r" xmlns:h="' . $X . '"><h:template xmlns="urn:t"/></r>', '<j/>'],
	['<r xmlns:p="urn:p" xmlns:h="' . $X . '"><h:template xmlns:p="urn:q"/></r>', '<p:j/>'],
	['<r xmlns:h="' . $X . '"><h:template/></r>', '<j xmlns=""/>'],
	['<r xmlns="urn:r" xmlns:h="' . $X . '"><x><h:template/></x></r>', '<j/><h:template><z/></h:template>'],
];
foreach ($cases as $i => [$src, $in]) {
	$d = Dom\XMLDocument::createFromString($src);
	$t = $d->getElementsByTagNameNS($X, 'template')->item(0);
	$t->innerHTML = $in;
	echo "$i alone:  ", $d->saveXml($t), "\n";
	echo "$i outer:  ", $t->outerHTML, "\n";
	echo "$i parent: ", $d->saveXml($t->parentNode), "\n";
}
--EXPECT--
0 alone:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><j xmlns="urn:r"/></h:template>
0 outer:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><j xmlns="urn:r"/></h:template>
0 parent: <r xmlns="urn:r" xmlns:h="http://www.w3.org/1999/xhtml"><h:template><j/></h:template></r>
1 alone:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><p:j xmlns:p="urn:p" p:a="1"/></h:template>
1 outer:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><p:j xmlns:p="urn:p" p:a="1"/></h:template>
1 parent: <r xmlns:p="urn:p" xmlns:h="http://www.w3.org/1999/xhtml"><h:template><p:j p:a="1"/></h:template></r>
2 alone:  <template xmlns="http://www.w3.org/1999/xhtml"><p:j xmlns:p="urn:p"><k xmlns="urn:k"/></p:j></template>
2 outer:  <template xmlns="http://www.w3.org/1999/xhtml"><p:j xmlns:p="urn:p"><k xmlns="urn:k"/></p:j></template>
2 parent: <r xmlns:p="urn:p" xmlns="http://www.w3.org/1999/xhtml"><template><p:j><k xmlns="urn:k"/></p:j></template></r>
3 alone:  <template xmlns="http://www.w3.org/1999/xhtml"><j xmlns:p="urn:other" p:x="1"></j></template>
3 outer:  <template xmlns="http://www.w3.org/1999/xhtml"><j xmlns:p="urn:other" p:x="1"></j></template>
3 parent: <r xmlns:p="urn:p" xmlns="http://www.w3.org/1999/xhtml"><template><j xmlns:p="urn:other" p:x="1"></j></template></r>
4 alone:  <h:template xmlns:h="http://www.w3.org/1999/xhtml" xmlns="urn:t"><j/></h:template>
4 outer:  <h:template xmlns:h="http://www.w3.org/1999/xhtml" xmlns="urn:t"><j/></h:template>
4 parent: <r xmlns="urn:r" xmlns:h="http://www.w3.org/1999/xhtml"><h:template xmlns="urn:t"><j/></h:template></r>
5 alone:  <h:template xmlns:h="http://www.w3.org/1999/xhtml" xmlns:p="urn:q"><p:j/></h:template>
5 outer:  <h:template xmlns:h="http://www.w3.org/1999/xhtml" xmlns:p="urn:q"><p:j/></h:template>
5 parent: <r xmlns:p="urn:p" xmlns:h="http://www.w3.org/1999/xhtml"><h:template xmlns:p="urn:q"><p:j/></h:template></r>
6 alone:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><j xmlns=""/></h:template>
6 outer:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><j xmlns=""/></h:template>
6 parent: <r xmlns:h="http://www.w3.org/1999/xhtml"><h:template><j xmlns=""/></h:template></r>
7 alone:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><j xmlns="urn:r"/><h:template></h:template></h:template>
7 outer:  <h:template xmlns:h="http://www.w3.org/1999/xhtml"><j xmlns="urn:r"/><h:template></h:template></h:template>
7 parent: <x xmlns="urn:r"><h:template xmlns:h="http://www.w3.org/1999/xhtml"><j/><h:template></h:template></h:template></x>
