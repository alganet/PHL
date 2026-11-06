--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An adopted node takes its entity-reference strings with it
--FILE--
<?php
// Adopting a parsed node into another document re-homes every string it
// carries -- an attribute's entity reference included -- so both documents
// can be serialized and freed independently.
$source = new DOMDocument;
$source->loadXML("<!DOCTYPE root [<!ENTITY who \"world\">]>\n<root><item label=\"hello &who;\" n=\"1\"/><item n=\"2\"/></root>");
$target = new DOMDocument;
$target->loadHTML('<div>x</div>', LIBXML_NOERROR);
$div = $target->documentElement->firstChild->firstChild;
foreach ($source->getElementsByTagName('item') as $item) {
    $div->appendChild($target->adoptNode($item->cloneNode(true)));
}
echo $target->saveXML($div), "\n";
echo $source->saveXML($source->documentElement), "\n";
unset($source);
echo $target->saveXML($div), "\n";
--EXPECT--
<div>x<item label="hello &who;" n="1"/><item n="2"/></div>
<root><item label="hello &who;" n="1"/><item n="2"/></root>
<div>x<item label="hello &who;" n="1"/><item n="2"/></div>
