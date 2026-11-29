--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: an id inside a template's content, parsed or written by innerHTML, is not in the document's ID table
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
// php 8.5.13 (GH-23334): getElementById() and XPath id() never reach a
// template's content.
$html = '<!doctype html><body><div id="host"><template id="tpl"><div id="inner">HELLO</div></template></div>';
$doc = Dom\HTMLDocument::createFromString($html, LIBXML_NOERROR);
var_dump($doc->getElementById('inner'));
var_dump((new Dom\XPath($doc))->query("id('inner')")->length);
var_dump($doc->getElementById('tpl')->innerHTML);

$doc = Dom\HTMLDocument::createFromString($html, LIBXML_NOERROR);
$tpl = $doc->getElementById('tpl');
$tpl->innerHTML = '<p id="set">WORLD</p><template><b id="deep">x</b></template>';
var_dump((new Dom\XPath($doc))->query("id('set')")->length);
var_dump($doc->getElementById('set'), $doc->getElementById('deep'));
var_dump($tpl->innerHTML);
$doc->getElementById('host')->innerHTML = '<i id="out">o</i>';
var_dump($doc->getElementById('out')->tagName);
?>
--EXPECT--
NULL
int(0)
string(27) "<div id="inner">HELLO</div>"
int(0)
NULL
NULL
string(60) "<p id="set">WORLD</p><template><b id="deep">x</b></template>"
string(1) "I"
