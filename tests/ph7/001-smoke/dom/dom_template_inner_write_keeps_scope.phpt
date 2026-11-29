--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
What innerHTML writes into a template's content takes the namespaces in scope at the template
--FILE--
<?php
/* A template's content is a fragment parented on the template, and its
 * namespace scope is the template's: what `innerHTML =` writes there takes
 * the bindings in scope at the template, as any other element's children do.
 * libxml's own namespace searches stop at the first ancestor that is not an
 * element on newer releases, so each node written was given a declaration of
 * its own -- `<i xmlns="...">` under a template that already binds it. */
$tplScopeShow = function (string $tag, $doc, $node): void {
	echo $tag, ': ', $doc->saveXml($node), "\n";
};
$tplScopeX = 'http://www.w3.org/1999/xhtml';

/* An HTML document: the element and its content are both in the html namespace. */
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><body><template></template><div></div>', LIBXML_NOERROR);
$t = $h->querySelector('template');
$t->innerHTML = '<i>z<b>k</b></i>';
$tplScopeShow('html template', $h, $t);
$h->querySelector('div')->innerHTML = '<i>z<b>k</b></i>';
$tplScopeShow('html div     ', $h, $h->querySelector('div'));
$t->innerHTML = '<svg><g/></svg><p>x</p>';
$tplScopeShow('html svg     ', $h, $t);
echo $h->saveXml($h->body), "\n";

/* XML documents: the default binding, a prefixed one, and one rebound inside. */
$chunks = ['<i>z<b>k</b></i>', '<i a="1">z</i>t', '<i xmlns:x="urn:x"><x:y x:at="1"/></i>',
	'<k xmlns="urn:k"><m/></k>', '<template><u/></template>'];
$sources = [
	"<html xmlns=\"$tplScopeX\"><template/></html>",
	"<h:html xmlns:h=\"$tplScopeX\"><h:template/></h:html>",
	"<html xmlns=\"$tplScopeX\" xmlns:x=\"urn:x\"><body><template/></body></html>",
];
foreach ($sources as $si => $src) {
	foreach ($chunks as $ci => $chunk) {
		$d = Dom\XMLDocument::createFromString($src);
		$t = $d->getElementsByTagNameNS($tplScopeX, 'template')->item(0);
		$t->innerHTML = $chunk;
		$tplScopeShow("xml $si.$ci", $d, $t);
		if ($ci === 0) {
			echo $d->saveXml(), "\n";
		}
	}
}
--EXPECT--
html template: <template xmlns="http://www.w3.org/1999/xhtml"><i>z<b>k</b></i></template>
html div     : <div xmlns="http://www.w3.org/1999/xhtml"><i>z<b>k</b></i></div>
html svg     : <template xmlns="http://www.w3.org/1999/xhtml"><svg xmlns="http://www.w3.org/2000/svg"><g/></svg><p>x</p></template>
<body xmlns="http://www.w3.org/1999/xhtml"><template><svg xmlns="http://www.w3.org/2000/svg"><g/></svg><p>x</p></template><div><i>z<b>k</b></i></div></body>
xml 0.0: <template xmlns="http://www.w3.org/1999/xhtml"><i>z<b>k</b></i></template>
<?xml version="1.0" encoding="UTF-8"?>
<html xmlns="http://www.w3.org/1999/xhtml"><template><i>z<b>k</b></i></template></html>
xml 0.1: <template xmlns="http://www.w3.org/1999/xhtml"><i a="1">z</i>t</template>
xml 0.2: <template xmlns="http://www.w3.org/1999/xhtml"><i xmlns:x="urn:x"><x:y x:at="1"/></i></template>
xml 0.3: <template xmlns="http://www.w3.org/1999/xhtml"><k xmlns="urn:k"><m/></k></template>
xml 0.4: <template xmlns="http://www.w3.org/1999/xhtml"><template></template></template>
xml 1.0: <h:template xmlns:h="http://www.w3.org/1999/xhtml"><i>z<b>k</b></i></h:template>
<?xml version="1.0" encoding="UTF-8"?>
<h:html xmlns:h="http://www.w3.org/1999/xhtml"><h:template><i>z<b>k</b></i></h:template></h:html>
xml 1.1: <h:template xmlns:h="http://www.w3.org/1999/xhtml"><i a="1">z</i>t</h:template>
xml 1.2: <h:template xmlns:h="http://www.w3.org/1999/xhtml"><i xmlns:x="urn:x"><x:y x:at="1"/></i></h:template>
xml 1.3: <h:template xmlns:h="http://www.w3.org/1999/xhtml"><k xmlns="urn:k"><m/></k></h:template>
xml 1.4: <h:template xmlns:h="http://www.w3.org/1999/xhtml"><template><u/></template></h:template>
xml 2.0: <template xmlns="http://www.w3.org/1999/xhtml"><i>z<b>k</b></i></template>
<?xml version="1.0" encoding="UTF-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" xmlns:x="urn:x"><body><template><i>z<b>k</b></i></template></body></html>
xml 2.1: <template xmlns="http://www.w3.org/1999/xhtml"><i a="1">z</i>t</template>
xml 2.2: <template xmlns="http://www.w3.org/1999/xhtml"><i xmlns:x="urn:x"><x:y x:at="1"/></i></template>
xml 2.3: <template xmlns="http://www.w3.org/1999/xhtml"><k xmlns="urn:k"><m/></k></template>
xml 2.4: <template xmlns="http://www.w3.org/1999/xhtml"><template></template></template>
