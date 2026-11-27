--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
:nth-child() and :nth-last-child() count an "of" selector with combinators the way lexbor's walk does
--FILE--
<?php
/* lexbor matches an `of S` as a chain of entries and keeps its place between
 * siblings: once the element is counted, each sibling is tried from the entry
 * the walk stopped on -- the leftmost compound -- so `div > li` counts every
 * sibling whose parent is a div, which is every sibling. A failure backs off
 * to the nearest descendant or `~` entry on its right, else moves on to the
 * next list item for good. */
$h = '<div id=a><ul class=y><li id=1>a<li id=2 class=x>b<li id=3 class="x y">c</ul><p><li id=4>d</li><li id=5 class=x>e</li></p>'
   . '<div id=b><li id=6 class=y>f<li id=7 class=x>g</div></div><section><li id=8><li id=9 class=x><span id=s1></span><span id=s2 class=x></span></section>';
$d = Dom\HTMLDocument::createFromString($h, LIBXML_NOERROR);
$sels = [
    'li:nth-child(1 of div > li)', 'li:nth-child(2 of div > li)', 'li:nth-last-child(1 of div > li)',
    'li:nth-child(odd of div li)', 'li:nth-child(1 of ul > li)', 'li:nth-child(1 of section > .x)',
    'li:nth-child(n of div li, .x)', 'li:nth-child(2 of p > li, div > li)', 'li:nth-last-child(2 of * li.x)',
    ':nth-child(1 of li + li)', ':nth-child(2 of li + li)', ':nth-child(1 of li ~ .x)', ':nth-last-child(1 of li ~ .x)',
    ':nth-child(odd of .y li, section span)', ':nth-last-child(even of li + span, li)', ':nth-child(3 of div > ul > li)',
    ':nth-child(2 of .y > .x, li)', ':nth-last-child(n+2 of section > *)', ':nth-child(-n+2 of div li.x)',
];
foreach ($sels as $q) {
    printf("%-42s %s\n", $q, implode(',', array_map(fn($e) => $e->id ?: $e->localName, iterator_to_array($d->querySelectorAll($q)))));
}
--EXPECT--
li:nth-child(1 of div > li)                6
li:nth-child(2 of div > li)                7
li:nth-last-child(1 of div > li)           7
li:nth-child(odd of div li)                1,3,4,6
li:nth-child(1 of ul > li)                 1
li:nth-child(1 of section > .x)            
li:nth-child(n of div li, .x)              1,2,3,4,5,6,7,9
li:nth-child(2 of p > li, div > li)        7
li:nth-last-child(2 of * li.x)             2
:nth-child(1 of li + li)                   2,5,7,9
:nth-child(2 of li + li)                   3
:nth-child(1 of li ~ .x)                   2,5,7,9
:nth-last-child(1 of li ~ .x)              3,7,9
:nth-child(odd of .y li, section span)     1,3,s1
:nth-last-child(even of li + span, li)     2,4,6,8
:nth-child(3 of div > ul > li)             
:nth-child(2 of .y > .x, li)               2,5,7,9
:nth-last-child(n+2 of section > *)        8
:nth-child(-n+2 of div li.x)               2,7
