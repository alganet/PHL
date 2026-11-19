--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the HTML serializer writes an entity reference back by name, in an attribute value and in content, whether or not its declaration came along
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$xml = Dom\XMLDocument::createFromString(<<<XML
<!DOCTYPE root [
    <!ENTITY foo "foo">
    <!ENTITY amp2 "a&amp;b">
]>
<root><el x="&foo;bar&foo;" y="&amp;&lt;&amp2;&#38;" z='"&foo;"'/><t>&foo;</t></root>
XML);
$el = $xml->documentElement->firstChild;
echo $xml->saveXml(), "\n";
var_dump($el->getAttribute('x'), $el->getAttribute('y'));
$html = Dom\HTMLDocument::createEmpty();
$html->append($html->importNode($xml->documentElement, true));
echo $html->saveHtml(), "\n";
echo $html->documentElement->outerHTML, "\n";
echo $html->documentElement->innerHTML, "\n";
$h2 = Dom\HTMLDocument::createFromString('<p a="x&amp;y&quot;z&nbsp;">t</p>', LIBXML_NOERROR);
echo $h2->saveHtml(), "\n";
$o = new DOMDocument; $o->loadXML('<!DOCTYPE r [<!ENTITY foo "foo">]><r a="&foo;b"/>');
$oh = new DOMDocument; $oh->appendChild($oh->importNode($o->documentElement, true)); echo $oh->saveHTML();
--EXPECT--
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE root [
<!ENTITY foo "foo">
<!ENTITY amp2 "a&amp;b">
]>
<root><el x="&foo;bar&foo;" y="&amp;&lt;&amp2;&amp;" z="&quot;&foo;&quot;"/><t>&foo;</t></root>
string(9) "foobarfoo"
string(6) "&<a&b&"
<root><el x="&foo;bar&foo;" y="&amp;<&amp2;&amp;" z="&quot;&foo;&quot;"></el><t>&foo;</t></root>
<root><el x="&foo;bar&foo;" y="&amp;<&amp2;&amp;" z="&quot;&foo;&quot;"></el><t>&foo;</t></root>
<el x="&foo;bar&foo;" y="&amp;<&amp2;&amp;" z="&quot;&foo;&quot;"></el><t>&foo;</t>
<html><head></head><body><p a="x&amp;y&quot;z&nbsp;">t</p></body></html>
<r a="&foo;b"></r>
