--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A selector compound opening with a nested pseudo-class is tried only at the nearest ancestor or sibling, as lexbor does
--FILE--
<?php
/* A compound that OPENS with :not(), :is(), :where(), :has() or an
 * :nth-child(of S) is tried only against the first element a descendant or
 * `~` search meets -- the nearest ancestor, the nearest earlier sibling --
 * and a no there ends the search. A simple to its right failing searches on,
 * and so does a compound opening with `*`. */
$h = '<div id=a class=a><p id=p class=x><span id=s class=y></span></p></div>'
   . '<div id=b><p id=q><span id=t class=y></span></p></div>'
   . '<section id=c class=x><i id=i></i><b id=bb class=y></b><u id=u class=x></u><em id=em class=y></em></section>';
$d = Dom\HTMLDocument::createFromString($h, LIBXML_NOERROR);
$sels = [
    ':not(.x) .y', '*:not(.x) .y', 'div:not(.x) .y', ':not(.x).y .y', ':not(.x) > .y',
    ':is(.a) .y', ':where(div) .y', ':is(div) span', ':has(i) .y', ':has(span) .y',
    ':not(.x) ~ .y', ':is(i) ~ .y', ':not(.y) ~ em', 'div :not(.x) .y', ':not(.zz) span',
    ':nth-child(1 of p) .y', ':not(:is(.a) .y)', 'em:not(:not(.x) ~ .y)',
];
$all = iterator_to_array($d->querySelectorAll('*'));
foreach ($sels as $q) {
    $m = '';
    foreach ($all as $e) {
        $m .= $e->matches($q) ? '1' : '0';
    }
    $c = $d->getElementById('em')->closest($q);
    printf("%-24s %-14s %s %s\n", $q, implode(',', array_map(fn($e) => $e->id ?: $e->localName, iterator_to_array($d->querySelectorAll($q)))), $m, $c ? $c->id : '-');
}
/* the same walk inside an `of S` */
foreach ([':nth-child(n of :not(.x) .y)', ':nth-last-child(odd of :not(.x) ~ .y)', ':nth-child(1 of :is(i) ~ *)'] as $q) {
    printf("%-38s %s\n", $q, implode(',', array_map(fn($e) => $e->id ?: $e->localName, iterator_to_array($d->querySelectorAll($q)))));
}
--EXPECT--
:not(.x) .y              t              00000000100000 -
*:not(.x) .y             s,t,bb,em      00000100100101 em
div:not(.x) .y           s,t            00000100100000 -
:not(.x).y .y                           00000000000000 -
:not(.x) > .y            t              00000000100000 -
:is(.a) .y                              00000000000000 -
:where(div) .y                          00000000000000 -
:is(div) span                           00000000000000 -
:has(i) .y               bb,em          00000000000101 em
:has(span) .y            s,t            00000100100000 -
:not(.x) ~ .y            bb             00000000000100 -
:is(i) ~ .y              bb             00000000000100 -
:not(.y) ~ em            em             00000000000001 em
div :not(.x) .y          t              00000000100000 -
:not(.zz) span           s,t            00000100100000 -
:nth-child(1 of p) .y    s,t            00000100100000 -
:not(:is(.a) .y)         html,head,body,a,p,s,b,q,t,c,i,bb,u,em 11111111111111 em
em:not(:not(.x) ~ .y)    em             00000000000001 em
:nth-child(n of :not(.x) .y)           t
:nth-last-child(odd of :not(.x) ~ .y)  
:nth-child(1 of :is(i) ~ *)            bb
