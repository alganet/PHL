--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SimpleXMLElement that never ran its constructor refuses its doors as not properly initialized
--EXTENSIONS--
simplexml
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Deferred extends SimpleXMLElement {
    public function __construct() {}
}

$doors = [
    'count'            => fn($s) => $s->count(),
    'count()'          => fn($s) => count($s),
    'xpath'            => fn($s) => $s->xpath('/r'),
    'register prefix'  => fn($s) => $s->registerXPathNamespace('p', 'urn:p'),
    'asXML'            => fn($s) => $s->asXML(),
    'getNamespaces'    => fn($s) => $s->getNamespaces(),
    'getDocNamespaces' => fn($s) => $s->getDocNamespaces(),
    'children'         => fn($s) => $s->children(),
    'attributes'       => fn($s) => $s->attributes(),
    'getName'          => fn($s) => $s->getName(),
    'addChild'         => fn($s) => $s->addChild('k'),
    'addAttribute'     => fn($s) => $s->addAttribute('k', 'v'),
    'rewind'           => fn($s) => $s->rewind(),
    'foreach'          => function ($s) { foreach ($s as $v) {} },
    'read'             => fn($s) => $s->kid,
    'write'            => function ($s) { $s->kid = 'v'; },
    'isset'            => fn($s) => isset($s->kid),
    'unset'            => function ($s) { unset($s->kid); },
    'offset read'      => fn($s) => $s['at'],
    'offset write'     => function ($s) { $s['at'] = 'v'; },
    'offset isset'     => fn($s) => isset($s['at']),
    'offset unset'     => function ($s) { unset($s['at']); },
    'nested write'     => function ($s) { $s->kid['at'] = 'v'; },
    // the few doors php answers anyway
    '__toString'       => fn($s) => $s->__toString(),
    'valid'            => fn($s) => $s->valid(),
    'next'             => fn($s) => $s->next(),
    'hasChildren'      => fn($s) => $s->hasChildren(),
    'getChildren'      => fn($s) => $s->getChildren(),
];
foreach ($doors as $label => $door) {
    foreach ([new Deferred(), (new ReflectionClass('SimpleXMLElement'))->newInstanceWithoutConstructor()] as $i => $s) {
        try {
            $r = $door($s);
            echo $label, " #$i: ", var_export($r, true), "\n";
        } catch (Error $e) {
            echo $label, " #$i: ", $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECTF--
count #0: SimpleXMLElement is not properly initialized
count #1: SimpleXMLElement is not properly initialized
count() #0: SimpleXMLElement is not properly initialized
count() #1: SimpleXMLElement is not properly initialized
xpath #0: SimpleXMLElement is not properly initialized
xpath #1: SimpleXMLElement is not properly initialized
register prefix #0: SimpleXMLElement is not properly initialized
register prefix #1: SimpleXMLElement is not properly initialized
asXML #0: SimpleXMLElement is not properly initialized
asXML #1: SimpleXMLElement is not properly initialized
getNamespaces #0: SimpleXMLElement is not properly initialized
getNamespaces #1: SimpleXMLElement is not properly initialized
getDocNamespaces #0: SimpleXMLElement is not properly initialized
getDocNamespaces #1: SimpleXMLElement is not properly initialized
children #0: SimpleXMLElement is not properly initialized
children #1: SimpleXMLElement is not properly initialized
attributes #0: SimpleXMLElement is not properly initialized
attributes #1: SimpleXMLElement is not properly initialized
getName #0: SimpleXMLElement is not properly initialized
getName #1: SimpleXMLElement is not properly initialized

Warning: SimpleXMLElement::addChild(): Cannot add child. Parent is not a permanent member of the XML tree in %s on line 17
addChild #0: SimpleXMLElement is not properly initialized

Warning: SimpleXMLElement::addChild(): Cannot add child. Parent is not a permanent member of the XML tree in %s on line 17
addChild #1: SimpleXMLElement is not properly initialized

Warning: SimpleXMLElement::addAttribute(): Unable to locate parent Element in %s on line 18
addAttribute #0: SimpleXMLElement is not properly initialized

Warning: SimpleXMLElement::addAttribute(): Unable to locate parent Element in %s on line 18
addAttribute #1: SimpleXMLElement is not properly initialized
rewind #0: SimpleXMLElement is not properly initialized
rewind #1: SimpleXMLElement is not properly initialized
foreach #0: SimpleXMLElement is not properly initialized
foreach #1: SimpleXMLElement is not properly initialized
read #0: SimpleXMLElement is not properly initialized
read #1: SimpleXMLElement is not properly initialized
write #0: SimpleXMLElement is not properly initialized
write #1: SimpleXMLElement is not properly initialized
isset #0: SimpleXMLElement is not properly initialized
isset #1: SimpleXMLElement is not properly initialized
unset #0: SimpleXMLElement is not properly initialized
unset #1: SimpleXMLElement is not properly initialized
offset read #0: SimpleXMLElement is not properly initialized
offset read #1: SimpleXMLElement is not properly initialized
offset write #0: SimpleXMLElement is not properly initialized
offset write #1: SimpleXMLElement is not properly initialized
offset isset #0: SimpleXMLElement is not properly initialized
offset isset #1: SimpleXMLElement is not properly initialized
offset unset #0: SimpleXMLElement is not properly initialized
offset unset #1: SimpleXMLElement is not properly initialized
nested write #0: SimpleXMLElement is not properly initialized
nested write #1: SimpleXMLElement is not properly initialized
__toString #0: ''
__toString #1: ''
valid #0: false
valid #1: false
next #0: NULL
next #1: NULL
hasChildren #0: false
hasChildren #1: false
getChildren #0: NULL
getChildren #1: NULL
