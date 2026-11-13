--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Selector names fold case where lexbor folds them
--DESCRIPTION--
php's selector engine (lexbor) reads pseudo-class and pseudo-element names
case-insensitively everywhere (`li:FIRST-CHILD`, `:NTH-CHILD(ODD)`), naming
them as written in a refusal (`Not supported: BEFORE`). In an HTML document
it lowercases a type or attribute name before comparing it with an element
in the HTML namespace, so `LI` and `[DATA-K]` match there, while an SVG
element and every element of an XML document compare exactly. Here every
name compared exactly, so `LI` matched nothing and an uppercase pseudo was an
unexpected token.
--FILE--
<?php
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><ul><li ID=a Data-K=v class=X>1</li><li>2</li></ul><svg><Rect/><rect/><foreignObject/></svg>', LIBXML_NOERROR);
$x = Dom\XMLDocument::createFromString('<r><li ID="a" class="X">1</li><LI>2</LI></r>');
function t($d, $s, $l) { try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = $e->localName . ($e->textContent !== '' ? '=' . $e->textContent : ''); echo "$l $s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$l $s: ", $e->getMessage(), "\n"; } }
foreach (['LI', 'Li', 'li', '[id]', '[ID]', '[data-k]', '[DATA-K]', '[id=A]', '[id=a i]', '.x', '.X', 'li:FIRST-CHILD', 'li:First-Child', 'li:NTH-CHILD(ODD)', 'li:NOT(.x)', 'li:IS(li)', 'LI:HAS(*)', 'li::BEFORE', 'li:HOVER', 'li:BLANK', 'rect', 'RECT', 'Rect', 'foreignObject', 'foreignobject', 'FOREIGNOBJECT', '*|RECT', 'UL > LI', 'li:Nth-Last-Child(1)', 'li:ONLY-CHILD', 'li:EMPTY', 'LI:Where(*)'] as $s) {
  t($h, $s, 'H'); t($x, $s, 'X');
}

--EXPECT--
H LI: li=1,li=2
X LI: LI=2
H Li: li=1,li=2
X Li: 
H li: li=1,li=2
X li: li=1
H [id]: li=1
X [id]: 
H [ID]: li=1
X [ID]: li=1
H [data-k]: li=1
X [data-k]: 
H [DATA-K]: li=1
X [DATA-K]: 
H [id=A]: 
X [id=A]: 
H [id=a i]: li=1
X [id=a i]: 
H .x: 
X .x: 
H .X: li=1
X .X: li=1
H li:FIRST-CHILD: li=1
X li:FIRST-CHILD: li=1
H li:First-Child: li=1
X li:First-Child: li=1
H li:NTH-CHILD(ODD): li=1
X li:NTH-CHILD(ODD): li=1
H li:NOT(.x): li=1,li=2
X li:NOT(.x): li=1
H li:IS(li): li=1,li=2
X li:IS(li): li=1
H LI:HAS(*): 
X LI:HAS(*): 
H li::BEFORE: Invalid selector (Selectors. Not supported: BEFORE)
X li::BEFORE: Invalid selector (Selectors. Not supported: BEFORE)
H li:HOVER: 
X li:HOVER: 
H li:BLANK: :blank selector is not implemented because CSSWG has not yet decided its semantics (https://github.com/w3c/csswg-drafts/issues/1967)
X li:BLANK: :blank selector is not implemented because CSSWG has not yet decided its semantics (https://github.com/w3c/csswg-drafts/issues/1967)
H rect: rect,rect
X rect: 
H RECT: 
X RECT: 
H Rect: 
X Rect: 
H foreignObject: foreignObject
X foreignObject: 
H foreignobject: 
X foreignobject: 
H FOREIGNOBJECT: 
X FOREIGNOBJECT: 
H *|RECT: 
X *|RECT: 
H UL > LI: li=1,li=2
X UL > LI: 
H li:Nth-Last-Child(1): li=2
X li:Nth-Last-Child(1): 
H li:ONLY-CHILD: 
X li:ONLY-CHILD: 
H li:EMPTY: 
X li:EMPTY: 
H LI:Where(*): li=1,li=2
X LI:Where(*): LI=2
