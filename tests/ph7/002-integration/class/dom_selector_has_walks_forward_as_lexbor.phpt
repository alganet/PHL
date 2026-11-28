--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
:has() walks its argument forward from the anchor, taking a nested pseudo-class at the first element it meets, as lexbor does
--FILE--
<?php
/* lexbor walks a :has() argument LEFT to right from the anchor, an entry per
 * simple, each search resuming where it stopped. A pseudo-class it settles in
 * a nested walk (:not, :is, :where, :has, :nth-child of S) is taken at the
 * FIRST element the search meets: a no there fails the whole argument when it
 * is the argument's first entry, and so does one reached by `+` straight after
 * that first entry; further in, a descendant, `>` or `~` search carries on. */
$h = '<div id=a><p id=p1 class=x><span id=s1></span></p><p id=p2><span id=s2 class=y></span></p></div>'
   . '<div id=b><i id=i1></i><p id=p3 class=x></p><b id=b1></b><p id=p4></p></div>'
   . '<section id=c><u id=u1 class=x><em id=e1></em></u><u id=u2><em id=e2 class=y></em></u></section>';
$d = Dom\HTMLDocument::createFromString($h, LIBXML_NOERROR);
$sels = [
    'div:has(:not(.x))', 'div:has(> :not(.x))', 'div:has(:is(p))', 'div:has(> :where(p).x)',
    'div:has(p:not(.x))', 'div:has(* :not(.x))', 'div:has(i + :not(.x))', 'div:has(i ~ :not(.x))',
    'div:has(i.zz, :is(i) + :is(.x))', 'p:has(+ :not(p))', 'p:has(~ :not(b))', 'p:has(~ b + :not(p))',
    'section:has(u > :is(.y))', 'section:has(:is(u) > .y)', 'section:has(:has(.y))', 'section:has(> :has(em))',
    ':has(> :nth-child(1 of .x))', ':has(:nth-child(2 of u))',
];
foreach ($sels as $q) {
    printf("%-34s %s\n", $q, implode(',', array_map(fn($e) => $e->id ?: $e->localName, iterator_to_array($d->querySelectorAll($q)))));
}
--EXPECT--
div:has(:not(.x))                  b
div:has(> :not(.x))                b
div:has(:is(p))                    a
div:has(> :where(p).x)             a
div:has(p:not(.x))                 a,b
div:has(* :not(.x))                a
div:has(i + :not(.x))              
div:has(i ~ :not(.x))              b
div:has(i.zz, :is(i) + :is(.x))    b
p:has(+ :not(p))                   p3
p:has(~ :not(b))                   p1
p:has(~ b + :not(p))               
section:has(u > :is(.y))           c
section:has(:is(u) > .y)           
section:has(:has(.y))              
section:has(> :has(em))            c
:has(> :nth-child(1 of .x))        a,c
:has(:nth-child(2 of u))           
