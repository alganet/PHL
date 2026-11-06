--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML's addChild and addAttribute place namespaces by php's rules
--EXTENSIONS--
simplexml
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function show($label, $sxe) {
    echo str_pad($label, 26), preg_replace('/^<\?xml[^>]*>\n/', '', $sxe->asXML());
}

// the answered child filters by its namespace prefix
$x = new SimpleXMLElement('<r xmlns:n="urn:n"/>');
$kid = $x->addChild('n:kid', null, 'urn:n');
$kid->addChild('leaf', 'in n');
show('prefixed child', $x);
var_dump((string) $kid->leaf, isset($kid->leaf), count($kid->children()));

// a URI the parent already binds reuses that binding, prefix and all
$y = new SimpleXMLElement('<r xmlns:n="urn:n"/>');
$k2 = $y->addChild('kid', 'v', 'urn:n');
show('bound URI', $y);
var_dump(isset($k2['id']));
$k2->addAttribute('n:id', '1', 'urn:n');
var_dump(count($k2->attributes()), count($k2->attributes('urn:n')));

// a prefix without a URI is dropped
$z = new SimpleXMLElement('<r xmlns:n="urn:n"/>');
$z->addChild('n:plain', 'p');
$z->addAttribute('n:flag', 'f');
show('prefix, no URI', $z);

// an empty URI takes the child out of the default namespace
$d = new SimpleXMLElement('<r xmlns="urn:d"/>');
$d->addChild('in', 'default');
$d->addChild('out', 'none', '');
show('empty URI', $d);

// an attribute in a namespace needs a prefix
$a = new SimpleXMLElement('<r/>');
$a->addAttribute('loose', 'x', 'urn:a');
$a->addAttribute('p:tight', 'y', 'urn:a');
show('attribute namespace', $a);

// a colon in first place is no prefix
$c = new SimpleXMLElement('<r/>');
$c->addAttribute(':odd', 'z', 'urn:c');
show('leading colon', $c);
?>
--EXPECTF--
prefixed child            <r xmlns:n="urn:n"><n:kid><n:leaf>in n</n:leaf></n:kid></r>
string(4) "in n"
bool(true)
int(0)
bound URI                 <r xmlns:n="urn:n"><n:kid>v</n:kid></r>
bool(false)
int(0)
int(1)
prefix, no URI            <r xmlns:n="urn:n" flag="f"><plain>p</plain></r>
empty URI                 <r xmlns="urn:d"><in>default</in><out xmlns="">none</out></r>

Warning: SimpleXMLElement::addAttribute(): Attribute requires prefix for namespace in %s on line 35
attribute namespace       <r xmlns:p="urn:a" p:tight="y"/>

Warning: SimpleXMLElement::addAttribute(): Attribute requires prefix for namespace in %s on line 41
leading colon             <r/>
