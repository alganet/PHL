--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOM or SimpleXML document goes with the last reference to it
--FILE--
<?php
/* php frees a document -- its object and its tree -- when nothing names it or
 * any of its nodes any more: a DOMDocument subclass's destructor runs there,
 * and a loop that parses and drops documents runs in constant memory. A node
 * adopted into another document goes with the one it moved to. */
class FreedDoc extends DOMDocument { function __destruct() { echo "doc dtor\n"; } }
function made() { $d = new FreedDoc; echo "made\n"; }
made(); echo "after made\n";
function loaded() { $d = new FreedDoc; $d->loadXML('<r><a/></r>'); $e = $d->documentElement; echo "loaded\n"; }
loaded(); echo "after loaded\n";

function one($i) { $d = new DOMDocument; $d->loadXML("<r><a>$i</a><b x='1'/></r>"); return $d->documentElement->firstChild->textContent; }
function two($i) { $d = Dom\XMLDocument::createFromString("<r><a>$i</a></r>"); return (new Dom\XPath($d))->evaluate('string(//a)'); }
function three($i) { $s = simplexml_load_string("<r><a>$i</a></r>"); return (string)$s->a; }
foreach (['one', 'two', 'three'] as $fn) {
    $fn(0);
    $m0 = memory_get_usage();
    for ($i = 0; $i < 300; $i++) { $fn($i); }
    /* (a few hundred bytes is the allocator settling; a kept tree is ~2 KB each) */
    echo $fn, ": ", memory_get_usage() - $m0 < 4096 ? "constant" : "grew " . (memory_get_usage() - $m0), "\n";
}

/* a node adopted out of a temporary document */
$d = new DOMDocument; $d->loadXML('<r/>');
$x = $d->adoptNode((new DOMDocument)->createElement('a'));
$d->documentElement->appendChild($x);
echo $d->saveXML();

/* an entity declaration adopted into php 8.4's tree outlives its source */
$m = Dom\XMLDocument::createFromString('<!DOCTYPE r [<!ENTITY e "x">]><r/>');
$dst = Dom\XMLDocument::createEmpty();
$ent = $dst->adoptNode($m->doctype->entities->item(0));
unset($m);
echo get_class($ent), " ", $ent->nodeName, " ", $ent->ownerDocument === $dst ? "same" : "other", "\n";
unset($ent, $dst);
echo "end\n";
--EXPECT--
made
doc dtor
after made
loaded
doc dtor
after loaded
one: constant
two: constant
three: constant
<?xml version="1.0"?>
<r><a/></r>
Dom\Entity e same
end
