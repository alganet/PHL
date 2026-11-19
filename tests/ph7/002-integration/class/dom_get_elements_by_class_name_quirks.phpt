--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom getElementsByClassName() compares class names without case in a quirks-mode document
--DESCRIPTION--
In an HTML document the parser left in quirks mode -- no doctype, or one
that names a quirks doctype -- the query's tokens and an element's class
tokens are compared ASCII case-insensitively, as php's ordered-set parser
folds them. A no-quirks or limited-quirks document, and one built empty,
compare byte for byte.
--FILE--
<?php
$docs = [
    'quirks (no doctype)' => '<p class="Bar Foo">a</p><p class="bar">b</p><p class="BAZ">c</p>',
    'no quirks' => '<!doctype html><p class="Bar Foo">a</p><p class="bar">b</p><p class="BAZ">c</p>',
    'limited quirks' => '<!DOCTYPE html PUBLIC "-//W3C//DTD XHTML 1.0 Transitional//EN"><p class="Bar Foo">a</p><p class="bar">b</p>',
];
foreach ($docs as $label => $src) {
    $d = Dom\HTMLDocument::createFromString($src, LIBXML_NOERROR);
    foreach (['bar', 'BAR', 'foo bar', 'baz'] as $q) {
        $c = $d->getElementsByClassName($q);
        $t = [];
        foreach ($c as $el) {
            $t[] = $el->textContent;
        }
        echo "$label: '$q' => ", count($c), " [", implode(',', $t), "]\n";
    }
}
$e = Dom\HTMLDocument::createEmpty();
$p = $e->appendChild($e->createElement('p'));
$p->className = 'Bar';
echo "createEmpty: 'bar' => ", count($e->getElementsByClassName('bar')), "\n";

--EXPECT--
quirks (no doctype): 'bar' => 2 [a,b]
quirks (no doctype): 'BAR' => 2 [a,b]
quirks (no doctype): 'foo bar' => 1 [a]
quirks (no doctype): 'baz' => 1 [c]
no quirks: 'bar' => 1 [b]
no quirks: 'BAR' => 0 []
no quirks: 'foo bar' => 0 []
no quirks: 'baz' => 0 []
limited quirks: 'bar' => 1 [b]
limited quirks: 'BAR' => 0 []
limited quirks: 'foo bar' => 0 []
limited quirks: 'baz' => 0 []
createEmpty: 'bar' => 0
