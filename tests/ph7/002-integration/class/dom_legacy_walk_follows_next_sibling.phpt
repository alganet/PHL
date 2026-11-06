--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Walking childNodes or attributes follows the current node's next sibling
--EXTENSIONS--
dom
--FILE--
<?php
function shelf(): DOMElement {
    $doc = new DOMDocument();
    $doc->loadXML('<shelf a="1" b="2" c="3"><cup/><jug/><mug/><pot/></shelf>');
    return $doc->documentElement;
}

// removing the current child ends the walk: it has no next sibling any more
$s = shelf();
foreach ($s->childNodes as $i => $n) {
    echo "$i:{$n->nodeName} ";
    if ($i === 1) {
        $n->remove();
    }
}
echo "\n";

// removing an earlier child does not skip: the walk goes on from the current node
$s = shelf();
foreach ($s->childNodes as $i => $n) {
    echo "$i:{$n->nodeName} ";
    if ($i === 2) {
        $s->firstChild->remove();
    }
}
echo "\n";

// a node inserted right after the current one is visited next
$s = shelf();
foreach ($s->childNodes as $i => $n) {
    echo "$i:{$n->nodeName} ";
    if ($i === 0) {
        $s->insertBefore($s->ownerDocument->createElement('lid'), $n->nextSibling);
    }
}
echo "\n";

// attributes walk the same way
$s = shelf();
foreach ($s->attributes as $name => $attr) {
    echo "$name ";
    if ($name === 'a') {
        $s->removeAttribute('b');
    }
}
echo "\n";

// php 8.4's tree and the tag-name lists still go by index
$m = Dom\XMLDocument::createFromString('<shelf><cup/><jug/><mug/><pot/></shelf>');
foreach ($m->documentElement->childNodes as $i => $n) {
    echo "$i:{$n->nodeName} ";
    $n->remove();
}
echo "\n";
$s = shelf();
foreach ($s->getElementsByTagName('*') as $i => $n) {
    echo "$i:{$n->nodeName} ";
    if ($i === 0) {
        $n->remove();
    }
}
echo "\n";
?>
--EXPECT--
0:cup 1:jug 
0:cup 1:jug 2:mug 3:pot 
0:cup 1:lid 2:jug 3:mug 4:pot 
a c 
0:cup 1:mug 
0:cup 1:mug 2:pot 
