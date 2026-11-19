--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom selectors compare the values of HTML's case-insensitive attributes without case
--DESCRIPTION--
On an HTML element in an HTML document, an attribute selector compares the
value of the 45 attributes HTML lists (type, charset, lang, rel, ...) ASCII
case-insensitively under every operator, even with the `s` flag. Any other
attribute, a non-HTML element and an XML document compare exactly.
--FILE--
<?php
function q($d, $s) { echo str_pad($s, 30), " => ", count($d->querySelectorAll($s)), "\n"; }
$d = Dom\HTMLDocument::createFromString('<div type="AbC dEf" lang="EN-us" title="AbC" charset="Windows-1252"></div><svg type="AbC"></svg>', LIBXML_NOERROR);
$x = $d->body->appendChild($d->createElementNS('urn:x', 'div'));
$x->setAttribute('type', 'AbC');
foreach (['div[type="abc def"]', 'div[type~="abc"]', 'div[type^="ab"]', 'div[type$="EF"]',
          'div[type*="C D"]', 'div[lang|="en"]', 'div[type="abc def" s]', 'div[TYPE="abc def"]',
          'div[charseT="windows-1252"]', 'div[title="abc"]', 'div[title="abc" i]',
          'svg[type="abc"]', '[type="abc"]'] as $s) {
    q($d, $s);
}
echo "-- XML document\n";
$x = Dom\XMLDocument::createFromString('<r xmlns="http://www.w3.org/1999/xhtml"><div type="AbC"/></r>');
q($x, 'div[type="abc"]');
q($x, 'div[type="abc" i]');

--EXPECT--
div[type="abc def"]            => 1
div[type~="abc"]               => 1
div[type^="ab"]                => 1
div[type$="EF"]                => 1
div[type*="C D"]               => 1
div[lang|="en"]                => 1
div[type="abc def" s]          => 1
div[TYPE="abc def"]            => 1
div[charseT="windows-1252"]    => 1
div[title="abc"]               => 0
div[title="abc" i]             => 1
svg[type="abc"]                => 0
[type="abc"]                   => 0
-- XML document
div[type="abc"]                => 0
div[type="abc" i]              => 1
