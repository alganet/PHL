--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom querySelectorAll(): :link, :checked, :disabled, :enabled, :required, :optional, :read-write, :read-only and :placeholder-shown read the element as php's matcher does
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$html = <<<'H'
<!DOCTYPE html><body>
<a id=a1 href=x>l</a><a id=a2>n</a><area id=ar1 href=y><link id=lk href=z>
<input id=i1 type=checkbox checked><input id=i2 type=RADIO checked><input id=i3 type=checkbox><input id=i4 type=text checked>
<input id=i5 checked><select id=s1 required><option id=o1 selected>a</option><option id=o2>b</option></select>
<button id=b1 disabled>x</button><input id=i6 disabled><textarea id=t1 readonly placeholder=p></textarea><textarea id=t2></textarea>
<optgroup id=og disabled></optgroup><p id=p1 disabled>q</p><div id=d1 contenteditable>c</div><div id=d2 contenteditable=false>c</div>
<div id=d3 contenteditable=FALSE>c</div><input id=i7 placeholder=x required><input id=i8 readonly><input id=i9 READONLY>
<fieldset id=f1 disabled><legend id=lg><fieldset id=f2><input id=i10></fieldset></legend><fieldset id=f3><input id=i11></fieldset></fieldset>
<svg><a id=sa href=q/></svg>
</body>
H;
$d = Dom\HTMLDocument::createFromString($html, LIBXML_NOERROR);
$x = Dom\XMLDocument::createFromString('<!DOCTYPE r [<!ENTITY e "box"><!ATTLIST input checked CDATA "dflt">]><r xmlns="http://www.w3.org/1999/xhtml"><input id="x1" type="check&e;" checked=""/><input id="x2" type="checkbox"/><a id="x3" href=""/><input id="x4" p:checked="" xmlns:p="urn:p" type="radio"/><INPUT id="x5" type="checkbox" checked=""/><i xmlns="" id="x6" checked=""/></r>');
foreach (['link', 'any-link', 'checked', 'disabled', 'enabled', 'required', 'optional', 'read-write', 'read-only', 'placeholder-shown', 'hover', 'focus', 'active'] as $p) {
  foreach (['html' => $d, 'xml' => $x] as $l => $doc) {
    $ids = [];
    foreach ($doc->querySelectorAll(":$p") as $n) { $ids[] = $n->getAttribute('id') ?: $n->localName; }
    echo ":$p $l => ", implode(' ', $ids), "\n";
  }
}
foreach (['input:not(:checked)', ':is(:disabled, :required)', 'fieldset:enabled input', ':read-only:not(:disabled)'] as $sel) {
    $ids = [];
    foreach ($d->querySelectorAll($sel) as $n) { $ids[] = $n->getAttribute('id') ?: $n->localName; }
    echo "$sel => ", implode(' ', $ids), "\n";
}
--EXPECT--
:link html => a1 ar1
:link xml => x3
:any-link html => a1 ar1
:any-link xml => x3
:checked html => i1 i2 o1
:checked xml => x1 x2
:disabled html => b1 i6 og f1 f3
:disabled xml => 
:enabled html => html head body a1 a2 ar1 lk i1 i2 i3 i4 i5 s1 o1 o2 t1 t2 p1 d1 d2 d3 i7 i8 i9 lg f2 i10 i11 svg sa
:enabled xml => r x1 x2 x3 x4 x5 x6
:required html => s1 i7
:required xml => 
:optional html => i1 i2 i3 i4 i5 i6 t1 t2 i8 i9 i10 i11
:optional xml => x1 x2 x4
:read-write html => i1 i2 i3 i4 i5 t2 d1 d3 i7 i10 i11
:read-write xml => x1 x2 x4
:read-only html => html head body a1 a2 ar1 lk s1 o1 o2 b1 i6 t1 og p1 d2 i8 i9 f1 lg f2 f3 svg sa
:read-only xml => r x3 x5 x6
:placeholder-shown html => t1 i7
:placeholder-shown xml => 
:hover html => 
:hover xml => 
:focus html => 
:focus xml => 
:active html => 
:active xml => 
input:not(:checked) => i3 i4 i5 i6 i7 i8 i9 i10 i11
:is(:disabled, :required) => s1 b1 i6 og i7 f1 f3
fieldset:enabled input => i10
:read-only:not(:disabled) => html head body a1 a2 ar1 lk s1 o1 o2 t1 p1 d2 i8 i9 lg f2 svg sa
