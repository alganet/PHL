--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's attribute map reads an empty namespace as null in getNamedItemNS(), and folds the name to ASCII lowercase for an HTML element of an HTML document in getNamedItem() and its [] door
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
echo "== gn\n";
(function () {
foreach (['<r xmlns:q="urn:q" bar="no-ns" q:bar="ns" q:only="x" xmlns="urn:d"/>', '<r xmlns:q="urn:q" q:bar="ns"/>'] as $src) {
    foreach ([new DOMDocument, null] as $legacy) {
        if ($legacy) { $legacy->loadXML($src); $e = $legacy->documentElement; echo "legacy\n"; }
        else { $e = Dom\XMLDocument::createFromString($src)->documentElement; echo "modern\n"; }
        foreach ([null, '', 'urn:q'] as $u) foreach (['bar', 'only', 'q:bar'] as $l) {
            $a = $e->attributes->getNamedItemNS($u, $l);
            echo '  ', var_export($u, true), ' ', $l, ' => ', $a === null ? 'NULL' : $a->nodeName . '=' . $a->nodeValue, ' | ', var_export($e->hasAttributeNS($u, $l), true), ' ', var_export($e->getAttributeNS($u, $l), true), "\n";
        }
    }
}
})();
echo "== rm\n";
(function () {
$d = Dom\HTMLDocument::createFromString('<p FOO="1" bar="2"></p><svg viewBox="0 0 1 1"/>', LIBXML_NOERROR);
$p = $d->querySelector('p'); $s = $d->querySelector('svg');
try { var_dump($p->attributes->removeNamedItem('BAR')->name); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump($p->attributes->getNamedItem('Foo')?->value, isset($p->attributes['FOO']), $s->attributes->getNamedItem('VIEWBOX'), $s->attributes->getNamedItem('viewBox')?->value);
try { var_dump($s->attributes->removeNamedItem('viewbox')); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
echo $d->body->innerHTML, "\n";
})();
echo "== html map\n";
$dom = Dom\HTMLDocument::createFromString('<!DOCTYPE html><html><body align="foo" foo:bar="baz"></body></html>');
$body = $dom->body;
$body->setAttributeNS("http://www.w3.org/2000/xmlns/", "xmlns:foo", "http://example.com/foo");
$attributes = $body->attributes;
foreach (["FOO:BAR", "foo:BAR", "foo:bar", "XmLnS:foo", "xmlns:foo"] as $n) {
    var_dump($attributes->getNamedItem($n)?->value, $attributes[$n]?->value);
}
--EXPECT--
== gn
legacy
  NULL bar => bar=no-ns | true 'no-ns'
  NULL only => q:only=x | false ''
  NULL q:bar => NULL | false ''
  '' bar => NULL | false ''
  '' only => NULL | false ''
  '' q:bar => NULL | false ''
  'urn:q' bar => q:bar=ns | true 'ns'
  'urn:q' only => q:only=x | true 'x'
  'urn:q' q:bar => NULL | false ''
modern
  NULL bar => bar=no-ns | true 'no-ns'
  NULL only => NULL | false NULL
  NULL q:bar => q:bar=ns | false NULL
  '' bar => bar=no-ns | true 'no-ns'
  '' only => NULL | false NULL
  '' q:bar => q:bar=ns | false NULL
  'urn:q' bar => q:bar=ns | true 'ns'
  'urn:q' only => q:only=x | true 'x'
  'urn:q' q:bar => NULL | false NULL
legacy
  NULL bar => q:bar=ns | false ''
  NULL only => NULL | false ''
  NULL q:bar => NULL | false ''
  '' bar => NULL | false ''
  '' only => NULL | false ''
  '' q:bar => NULL | false ''
  'urn:q' bar => q:bar=ns | true 'ns'
  'urn:q' only => NULL | false ''
  'urn:q' q:bar => NULL | false ''
modern
  NULL bar => NULL | false NULL
  NULL only => NULL | false NULL
  NULL q:bar => q:bar=ns | false NULL
  '' bar => NULL | false NULL
  '' only => NULL | false NULL
  '' q:bar => q:bar=ns | false NULL
  'urn:q' bar => q:bar=ns | true 'ns'
  'urn:q' only => NULL | false NULL
  'urn:q' q:bar => NULL | false NULL
== rm
Error: Call to undefined method Dom\NamedNodeMap::removeNamedItem()
string(1) "1"
bool(true)
NULL
string(7) "0 0 1 1"
Error: Call to undefined method Dom\NamedNodeMap::removeNamedItem()
<p foo="1" bar="2"></p><svg viewBox="0 0 1 1"></svg>
== html map
string(3) "baz"
string(3) "baz"
string(3) "baz"
string(3) "baz"
string(3) "baz"
string(3) "baz"
string(22) "http://example.com/foo"
string(22) "http://example.com/foo"
string(22) "http://example.com/foo"
string(22) "http://example.com/foo"
