--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Overwriting an attribute's value detaches the text nodes PHP still holds
--EXTENSIONS--
dom
--FILE--
<?php
$xml = '<!DOCTYPE tag [<!ENTITY u "unit">]><tag xmlns:m="urn:m" size="2&u;s" m:weight="5&u;g"/>';

foreach (['setAttribute', 'setAttributeNS', 'setAttribute by prefix'] as $door) {
    $doc = new DOMDocument();
    $doc->loadXML($xml);
    $tag = $doc->documentElement;
    $attr = $door === 'setAttribute'
        ? $tag->getAttributeNode('size')
        : $tag->getAttributeNodeNS('urn:m', 'weight');
    $head = $attr->firstChild;
    $ref = $attr->childNodes[1];
    $tail = $attr->lastChild;
    unset($attr);

    match ($door) {
        'setAttribute' => $tag->setAttribute('size', 'big'),
        'setAttributeNS' => $tag->setAttributeNS('urn:m', 'm:weight', 'heavy'),
        'setAttribute by prefix' => $tag->setAttribute('m:weight', 'light'),
    };

    echo $door, "\n";
    var_dump($head->textContent, $head->parentNode === null);
    var_dump($ref->nodeName, $ref->parentNode === null);
    var_dump($tail->textContent, $tail->parentNode === null);
    echo $doc->saveXML($tag), "\n";
}
?>
--EXPECT--
setAttribute
string(1) "2"
bool(true)
string(1) "u"
bool(true)
string(1) "s"
bool(true)
<tag xmlns:m="urn:m" size="big" m:weight="5&u;g"/>
setAttributeNS
string(1) "5"
bool(true)
string(1) "u"
bool(true)
string(1) "g"
bool(true)
<tag xmlns:m="urn:m" size="2&u;s" m:weight="heavy"/>
setAttribute by prefix
string(1) "5"
bool(true)
string(1) "u"
bool(true)
string(1) "g"
bool(true)
<tag xmlns:m="urn:m" size="2&u;s" m:weight="light"/>
