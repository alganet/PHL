--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone of a Dom\Element or Dom\DocumentFragment mints its own children/classList; a document's filled children is shared, as php's handlers do
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r class="a b"><x/><y/></r>');
$e = $d->documentElement;
$c = $e->children;
$l = $e->classList;
$k = clone $e;
var_dump($k->children === $c, $k->classList === $l, $k->children->length, $k->classList->value);
$k->append($d->createElement('z'));
$k->classList->add('c');
var_dump($c->length, $k->children->length, $e->getAttribute('class'), $k->getAttribute('class'));
var_dump($k->children->item(2)?->nodeName, $c->item(2)?->nodeName);

$x = Dom\XMLDocument::createFromString('<r class="a"><c/></r>');
$h = Dom\HTMLDocument::createFromString('<p class="q">x</p>', LIBXML_NOERROR);
$objs = ['XMLDocument' => $x, 'HTMLDocument' => $h, 'Element' => $x->documentElement, 'HTMLElement' => $h->body,
         'DocumentFragment' => (function () use ($x) { $f = $x->createDocumentFragment(); $f->append($x->createElement('q')); return $f; })()];
foreach ($objs as $label => $o) {
    foreach (['children', 'classList', 'implementation'] as $p) {
        if (!property_exists($o, $p)) {
            continue;
        }
        $before = $o->$p;
        $copy = clone $o;
        echo "$label::$p shared by the clone: ", var_export($copy->$p === $before, true), "\n";
    }
}

/* The clone outlives the original: its collections must be its own. */
$e2 = $d->createElement('e');
$e2->append($d->createElement('k'));
$e2->children;
$e2->classList;
$c2 = clone $e2;
unset($e2);
gc_collect_cycles();
echo $c2->children->length, " [", $c2->classList->value, "]\n";
--EXPECT--
bool(false)
bool(false)
int(2)
string(3) "a b"
int(2)
int(3)
string(3) "a b"
string(5) "a b c"
string(1) "z"
NULL
XMLDocument::children shared by the clone: true
XMLDocument::implementation shared by the clone: true
HTMLDocument::children shared by the clone: true
HTMLDocument::implementation shared by the clone: true
Element::children shared by the clone: false
Element::classList shared by the clone: false
HTMLElement::children shared by the clone: false
HTMLElement::classList shared by the clone: false
DocumentFragment::children shared by the clone: false
1 []
