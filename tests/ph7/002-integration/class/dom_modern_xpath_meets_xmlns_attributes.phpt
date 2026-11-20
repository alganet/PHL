--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
XPath over a modern document meets its xmlns declarations as attributes
--FILE--
<?php
$x = '<r xmlns="urn:r" xmlns:x="urn:x" a="1"><x:c xmlns:z="urn:z" z:a="1" b="2"/><d xmlns="" e="3"/></r>';
$d = Dom\XMLDocument::createFromString($x);
$xp = new Dom\XPath($d);
foreach (['//@*', '//@*[local-name()="x"]', '//@*[name()="xmlns:z"]', 'count(//@*)', 'string(/*/@*[1])', '//*[@*[namespace-uri()="http://www.w3.org/2000/xmlns/"]]', '/*/@*[2]/..', '//@*/parent::*'] as $q) {
  $r = $xp->evaluate($q);
  if ($r instanceof Dom\NodeList) { $o = []; foreach ($r as $n) $o[] = $n->nodeName . (isset($n->value) ? "=" . $n->value : ""); echo "$q => ", implode(' ', $o), "\n"; }
  else echo "$q => ", var_export($r, true), "\n";
}
$a = $xp->query('/*/@*')->item(0); var_dump($a === $d->documentElement->getAttributeNode('xmlns'));
$c = $d->documentElement->firstChild; echo count($xp->query('@*', $c)), "\n";
$xp->registerNamespace('php', 'http://php.net/xpath');
$xp->registerPhpFunctions();
function cb($nodes) { foreach ($nodes as $n) { if ($n->ownerElement) $n->ownerElement->setAttribute('added', 'y'); } return true; }
$r = $xp->query('//*[php:function("cb", @*)]');
echo count($r), "\n", $d->saveXml(), "\n";
foreach ($xp->query('//@*') as $n) echo $n->nodeName, " "; echo "\n";
echo $d->saveXml(), "\n";
$s = simplexml_import_dom($d);
foreach ($s->xpath('//@*') as $n) echo $n->getName(), "=", $n, " "; echo "\n";
$l = new DOMDocument; $l->loadXML($x); $lx = new DOMXPath($l); echo count($lx->query('//@*')), "\n";
--EXPECT--
//@* => xmlns=urn:r xmlns:x=urn:x a=1 xmlns:z=urn:z z:a=1 b=2 xmlns= e=3
//@*[local-name()="x"] => xmlns:x=urn:x
//@*[name()="xmlns:z"] => xmlns:z=urn:z
count(//@*) => 8.0
string(/*/@*[1]) => 'urn:r'
//*[@*[namespace-uri()="http://www.w3.org/2000/xmlns/"]] => r x:c d
/*/@*[2]/.. => r
//@*/parent::* => r x:c d
bool(true)
3
3
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:r" xmlns:x="urn:x" a="1" added="y"><x:c xmlns:z="urn:z" z:a="1" b="2" added="y"/><d xmlns="" e="3" added="y"/></r>
xmlns xmlns:x a added xmlns:z z:a b added xmlns e added 
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:r" xmlns:x="urn:x" a="1" added="y"><x:c xmlns:z="urn:z" z:a="1" b="2" added="y"/><d xmlns="" e="3" added="y"/></r>
xmlns=urn:r x=urn:x a=1 added=y z=urn:z a=1 b=2 added=y xmlns= e=3 added=y 
4
