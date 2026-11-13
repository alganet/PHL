--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
:is(), :where() and :has() forgive the items they cannot read, as lexbor does
--DESCRIPTION--
php's selector engine (lexbor) reads the list of :is(), :where() and :has()
forgivingly: an item it cannot read -- a bad token, an unknown or unsupported
pseudo, an empty one between commas -- is dropped, skipped whole with its
brackets and strings balanced, and only a list left with no item is refused,
with the first item's error. :blank is refused wherever it sits. :not()
forgives nothing, but a list ending in a comma is its empty-function
sentence, and like the others its `)` may be missing at the end of the input.
Here every one of those was an unexpected token.
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<ul><li class=x>1</li><li class=y>2</li><li>3</li></ul>', LIBXML_NOERROR);
foreach (['li:is(.x, )', 'li:is(.x,)', 'li:is(,.x)', 'li:is(.x,,.y)', 'li:is(.x, !, .y)', 'li:is(!)', 'li:is(.x', 'li:is(.x,', 'li:is(', 'li:is()', 'li:is( )', 'li:is(.x !)', 'li:is(.x .y, .y)', 'li:is(> .x)', 'li:is(.x, > .y)', 'li:is(:foo, .y)', 'li:is(::before, .y)', 'li:is(:blank, .y)', 'li:is(:hover, .y)', 'li:where(.x, )', 'li:where(!, .y)', 'li:where(.x', 'li:not(.x, )', 'li:not(!, .y)', 'li:not(.x', 'li:has(.x, )', 'li:has(!, .y)', 'li:is(.x, .y', 'li:is(.x) .z', 'li:is(.x, ) , p', 'li:is(:is(.x, ), .y)', 'li:is(1, .y)', 'li:is(.x, [a=)', 'li:is(.x, [a=b), .y', ':is(li, )'] as $s) {
  try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = $e->textContent; echo "$s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$s: ", $e->getMessage(), "\n"; }
}
foreach (['li:is(!, ?)', 'li:is(!, :foo)', 'li:is(:foo, !)', 'li:is(::before)', 'li:is(:foo)', 'li:is(, )', 'li:is(,)', 'li:is(.x, !', 'li:is(!, .y', 'li:has(!)', 'li:has(!, ?)', 'li:has(, )', 'li:where(!)', 'li:not(', 'li:not(.x,', 'li:not(.x, .y', 'li:not()', 'li:is(.x, :blank)', 'li:is(:blank, ! )', 'li:is(.x, .y, )', 'li:is(.x, :is(!), .y)', 'li:is(.x, (a), .y)', 'li:is(.x, "a), .y)', 'li:is(.x, [a="]"], .y)', 'li:is(.x, :nth-child(2n+1 foo), .y)', 'li:is(.x, :not(!), .y)', 'li:is(.x, :not(!, .y), .y)', 'li:is(:not(!))', 'li:is(.x, a|b, .y)', 'li:is(.x, *|li.y)'] as $s) {
  try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = $e->textContent; echo "$s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$s: ", $e->getMessage(), "\n"; }
}

--EXPECT--
li:is(.x, ): 1
li:is(.x,): 1
li:is(,.x): 1
li:is(.x,,.y): 1,2
li:is(.x, !, .y): 1,2
li:is(!): Invalid selector (Selectors. Unexpected token: !)
li:is(.x: 1
li:is(.x,: 1
li:is(: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
li:is(): Invalid selector (Selectors. Pseudo function can't be empty: is())
li:is( ): Invalid selector (Selectors. Pseudo function can't be empty: is())
li:is(.x !): Invalid selector (Selectors. Unexpected token: !)
li:is(.x .y, .y): 2
li:is(> .x): Invalid selector (Selectors. Unexpected token: >)
li:is(.x, > .y): 1
li:is(:foo, .y): 2
li:is(::before, .y): 2
li:is(:blank, .y): :blank selector is not implemented because CSSWG has not yet decided its semantics (https://github.com/w3c/csswg-drafts/issues/1967)
li:is(:hover, .y): 2
li:where(.x, ): 1
li:where(!, .y): 2
li:where(.x: 1
li:not(.x, ): Invalid selector (Selectors. Pseudo function can't be empty: not())
li:not(!, .y): Invalid selector (Selectors. Unexpected token: !)
li:not(.x: 2,3
li:has(.x, ): 
li:has(!, .y): 
li:is(.x, .y: 1,2
li:is(.x) .z: 
li:is(.x, ) , p: 1
li:is(:is(.x, ), .y): 1,2
li:is(1, .y): 2
li:is(.x, [a=): 1
li:is(.x, [a=b), .y: 1
:is(li, ): 1,2,3
li:is(!, ?): Invalid selector (Selectors. Unexpected token: !)
li:is(!, :foo): Invalid selector (Selectors. Unexpected token: !)
li:is(:foo, !): Invalid selector (Selectors. Unexpected token: foo)
li:is(::before): Invalid selector (Selectors. Not supported: before)
li:is(:foo): Invalid selector (Selectors. Unexpected token: foo)
li:is(, ): Invalid selector (Selectors. Unexpected token: ,)
li:is(,): Invalid selector (Selectors. Unexpected token: ,)
li:is(.x, !: 1
li:is(!, .y: 2
li:has(!): Invalid selector (Selectors. Unexpected token: !)
li:has(!, ?): Invalid selector (Selectors. Unexpected token: !)
li:has(, ): Invalid selector (Selectors. Unexpected token: ,)
li:where(!): Invalid selector (Selectors. Unexpected token: !)
li:not(: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
li:not(.x,: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
li:not(.x, .y: 3
li:not(): Invalid selector (Selectors. Pseudo function can't be empty: not())
li:is(.x, :blank): :blank selector is not implemented because CSSWG has not yet decided its semantics (https://github.com/w3c/csswg-drafts/issues/1967)
li:is(:blank, ! ): :blank selector is not implemented because CSSWG has not yet decided its semantics (https://github.com/w3c/csswg-drafts/issues/1967)
li:is(.x, .y, ): 1,2
li:is(.x, :is(!), .y): 1,2
li:is(.x, (a), .y): 1,2
li:is(.x, "a), .y): 1
li:is(.x, [a="]"], .y): 1,2
li:is(.x, :nth-child(2n+1 foo), .y): 1,2,3
li:is(.x, :not(!), .y): 1,2
li:is(.x, :not(!, .y), .y): 1,2
li:is(:not(!)): Invalid selector (Selectors. Unexpected token: !)
li:is(.x, a|b, .y): 1,2
li:is(.x, *|li.y): 1,2
