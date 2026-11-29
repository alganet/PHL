--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
In an XML document a template's innerHTML reads its children, not the content innerHTML writes
--FILE--
<?php
/* In an XML document `innerHTML` reads the element's own CHILDREN, a
 * template's too: php's XML serializer is handed the child list and never
 * asks for the template's content. `innerHTML =` on a template writes the
 * CONTENT, so in an XML document it reads back "" -- while the writers, which
 * do ask a template for its content, show what was written. An HTML document
 * reads the content, as its serializer does. */
$tplInnerX = 'http://www.w3.org/1999/xhtml';
$tplInnerShow = function (string $tag, $doc, $node): void {
	echo $tag, ': ', json_encode([$node->innerHTML, $doc->saveXml($node), $node->outerHTML]), "\n";
};

/* parsed: an XML parse leaves the children where they are, no content */
$d = Dom\XMLDocument::createFromString("<html xmlns=\"$tplInnerX\"><template><i/>x</template><p/></html>");
$t = $d->documentElement->firstChild;
$tplInnerShow('parsed  ', $d, $t);
/* written: the content takes it, the children stay as they were */
$t->innerHTML = '<b>w</b>';
$tplInnerShow('written ', $d, $t);
$t->innerHTML = '';
$tplInnerShow('emptied ', $d, $t);
/* built by a program, then written */
$e = $d->createElementNS($tplInnerX, 'template');
$d->documentElement->appendChild($e);
$e->innerHTML = '<i/>';
$tplInnerShow('built   ', $d, $e);
/* a template outside the html namespace is an ordinary element */
$o = $d->createElementNS('urn:o', 'template');
$d->documentElement->appendChild($o);
$o->innerHTML = '<i/>';
$tplInnerShow('other ns', $d, $o);
/* the parent's innerHTML writes the template with its content */
echo 'root    : ', json_encode($d->documentElement->innerHTML), "\n";

/* an HTML document reads the content */
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><body><template>a<i>b</i></template>', LIBXML_NOERROR);
$t = $h->querySelector('template');
$tplInnerShow('html    ', $h, $t);
$t->innerHTML = '<b>w</b>';
$tplInnerShow('html set', $h, $t);
--EXPECT--
parsed  : ["<i xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/i>x","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/template>","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/template>"]
written : ["<i xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/i>x","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><b>w<\/b><\/template>","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><b>w<\/b><\/template>"]
emptied : ["<i xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/i>x","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/template>","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/template>"]
built   : ["","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><i><\/i><\/template>","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><i><\/i><\/template>"]
other ns: ["<i xmlns=\"urn:o\"\/>","<template xmlns=\"urn:o\"><i\/><\/template>","<template xmlns=\"urn:o\"><i\/><\/template>"]
root    : "<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/template><p xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><\/p><template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><i><\/i><\/template><template xmlns=\"urn:o\"><i\/><\/template>"
html    : ["a<i>b<\/i>","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\">a<i>b<\/i><\/template>","<template>a<i>b<\/i><\/template>"]
html set: ["<b>w<\/b>","<template xmlns=\"http:\/\/www.w3.org\/1999\/xhtml\"><b>w<\/b><\/template>","<template><b>w<\/b><\/template>"]
