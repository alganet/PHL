--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SimpleXML element fetched as the base of a write is created, and a position appends
--EXTENSIONS--
simplexml
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function show($label, $x) {
    echo str_pad($label, 20), preg_replace('/^<\?xml[^>]*>\n/', '', $x->asXML());
}
$writes = [
    'three levels'       => function ($x) { $x->a->b->c = 'v'; },
    'position 0'         => function ($x) { $x->a[0]->b = 'v'; },
    'append'             => function ($x) { $x->a[]->b = 'v'; },
    'position past end'  => function ($x) { $x->a[1]->b = 'v'; },
    'deep position'      => function ($x) { $x->a->b[0]->c = 'v'; },
    'two appends'        => function ($x) { $x->a[]->b[]->c = 'v'; },
    'append a value'     => function ($x) { $x->a->b[] = 'v'; },
    'attribute of new'   => function ($x) { $x->a[]['k'] = 'v'; },
    'attribute deeper'   => function ($x) { $x->a->b['k'] = 'v'; },
    'append to existing' => function ($x) { $x->e[]->f = 'v'; },
    'existing position'  => function ($x) { $x->e[0]->g = 'v'; },
    'next position'      => function ($x) { $x->e[1]->h = 'v'; },
];
foreach ($writes as $label => $write) {
    $x = simplexml_load_string('<r><e/></r>');
    try {
        $write($x);
    } catch (Throwable $t) {
        echo get_class($t), ': ', $t->getMessage(), "\n";
    }
    show($label, $x);
}

// reading the same paths creates nothing
$x = simplexml_load_string('<r/>');
var_dump(isset($x->a->b), empty($x->a[0]), $x->a->b ?? 'none');
$unused = $x->a->b;
$unused = $x->a[0];
show('after reads', $x);
?>
--EXPECTF--
three levels        <r><e/><a><b><c>v</c></b></a></r>
position 0          <r><e/><a><b>v</b></a></r>
append              <r><e/><a><b>v</b></a></r>

Warning: {closure:%s:9}(): Cannot add element a number 1 when only 0 such elements exist in %s on line 9

Notice: Indirect modification of overloaded element of SimpleXMLElement has no effect in %s on line 9
Error: Attempt to assign property "b" on null
position past end   <r><e/><a/></r>
deep position       <r><e/><a><b><c>v</c></b></a></r>
two appends         <r><e/><a><b><c>v</c></b></a></r>
append a value      <r><e/><a><b>v</b></a></r>
attribute of new    <r><e/><a k="v"/></r>
attribute deeper    <r><e/><a><b k="v"/></a></r>
append to existing  <r><e/><e><f>v</f></e></r>
existing position   <r><e><g>v</g></e></r>
next position       <r><e/><e><h>v</h></e></r>
bool(false)
bool(true)
string(4) "none"
after reads         <r/>
