--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isEqualNode() compares the namespace declarations elements carry
--EXTENSIONS--
dom
--FILE--
<?php
$xml = '<set>'
    . '<i/>'
    . '<i xmlns:a="urn:a" xmlns:b="urn:b"/>'
    . '<i xmlns:b="urn:b" xmlns:a="urn:a"/>'
    . '<i xmlns:a="urn:other"/>'
    . '<o><i xmlns:a="urn:a"/></o>'
    . '<o><i/></o>'
    . '</set>';
$trees = [
    '2004' => function () use ($xml) { $d = new DOMDocument(); $d->loadXML($xml); return $d; },
    '8.4' => fn() => Dom\XMLDocument::createFromString($xml),
];
foreach ($trees as $label => $make) {
    $kids = $make()->documentElement->childNodes;
    echo $label, ":\n";
    foreach ($kids as $a) {
        $row = '';
        foreach ($kids as $b) {
            $row .= $a->isEqualNode($b) ? '=' : '.';
        }
        echo '  ', $row, "\n";
    }
}

// a declaration the DOM made for a factory's prefix
$old = new DOMDocument();
var_dump($old->createElementNS('urn:q', 'q:c')->isEqualNode($old->createElementNS('urn:q', 'q:c')));
$new = Dom\XMLDocument::createEmpty();
$spelled = $new->createElementNS('urn:q', 'q:c');
$spelled->setAttribute('xmlns:q', 'urn:q');
var_dump($new->createElementNS('urn:q', 'q:c')->isEqualNode($spelled));
?>
--EXPECT--
2004:
  =.....
  .==...
  .==...
  ...=..
  ....=.
  .....=
8.4:
  =.....
  .==...
  .==...
  ...=..
  ....=.
  .....=
bool(true)
bool(false)
