--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML refuses to write an element or attribute with an empty name
--EXTENSIONS--
simplexml
--FILE--
<?php
$x = simplexml_load_string('<r><a/></r>');
$writes = [
    'offset'               => function () use ($x) { $x[''] = 'v'; },
    'property'             => function () use ($x) { $x->{''} = 'v'; },
    'child offset'         => function () use ($x) { $x->a[''] = 'v'; },
    'attribute list'       => function () use ($x) { $x->a->attributes()[''] = 'v'; },
    'attribute property'   => function () use ($x) { $x->a->attributes()->{''} = 'v'; },
    'compound property'    => function () use ($x) { $x->{''} .= 'v'; },
    'compound offset'      => function () use ($x) { $x[''] .= 'v'; },
    'unmatched name'       => function () use ($x) { $m = $x->none; $m[''] = 'v'; },
];
foreach ($writes as $label => $write) {
    try {
        $write();
        echo $label, ": written\n";
    } catch (ValueError $e) {
        echo $label, ': ', $e->getMessage(), "\n";
    }
}
echo $x->asXML();
?>
--EXPECT--
offset: Cannot create attribute with an empty name
property: Cannot create element with an empty name
child offset: Cannot create attribute with an empty name
attribute list: Cannot create attribute with an empty name
attribute property: Cannot create element with an empty name
compound property: Cannot create element with an empty name
compound offset: Cannot create attribute with an empty name
unmatched name: Cannot create attribute with an empty name
<?xml version="1.0"?>
<r><a/></r>
