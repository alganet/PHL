--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
:nth-child() skips what follows its An+B, and reads `of S`, as lexbor does
--DESCRIPTION--
php's selector engine (lexbor) reads an nth-* function's An+B and then skips
the rest of the function up to its `)` -- nested brackets and strings
balanced, an unclosed function no refusal -- so `:nth-child(2n+1 foo)` and
`:nth-child(n-1.5)` (the identifier `n-1`, then `.5`) select. After the An+B
of :nth-child() and :nth-last-child() the identifier `of` starts a selector
list the count is taken among. An input that ends inside the An+B is lexbor's
"End Of File in pseudo function"; `of)` says the same, `of )` and a trailing
comma are the empty-function sentence. Here the rest was parsed and refused
and `of` was an unexpected token.
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<ul><li class=x>1</li><li>2</li><li class=x>3</li><li class=x>4</li><li>5</li><li class=x>6</li></ul>', LIBXML_NOERROR);
function t($d, $s) { try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = $e->textContent; echo "$s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$s: ", $e->getMessage(), "\n"; } }
foreach (['2n+1 foo', '2n-1.5.5', '2n-1 .5', '2n-1.5em', 'n-1.5x', '2n-1%', '2 .5', '2.', 'n-1.5', '2n-1.5', '-n-1.5', 'n-01.5', 'N-1.5', '2N-1.5', '2n-1.5 of li', '2n+1 2', '2n-1 x', '2 (x) y', '2 [ ) ] ', '2 "a)" ', '2 x', '2n+1 (', 'n off .x', 'n of(.x)', '2n+1.5', 'n-1x', 'n-1-'] as $n) {
  t($d, "li:nth-child($n)");
}
foreach (['li:nth-of-type(2n of .x)', 'li:nth-of-type(2n foo)', 'li:nth-last-of-type(1 x)', 'li:nth-child(', 'li:nth-child( ', 'li:nth-child(2n+', 'li:nth-last-child(n-', 'li:nth-of-type(', 'li:nth-child(2n+1 of .x)', 'li:nth-child(odd of .x)', 'li:nth-child(1 OF .x)', 'li:nth-last-child(1 of .x)', 'li:nth-child(n of)', 'li:nth-child(n of )', 'li:nth-last-child(n of )', 'li:nth-child(2n+1 of)', 'li:nth-child(2 of .x junk)', 'li:nth-child(2n+1 of .x', 'li:nth-child(2 of .x, )', 'li:nth-child(2 of .x,)', 'li:nth-child(-n+3 of .x)', 'li:nth-child(n of', 'li:nth-child(n of ', 'li:nth-child(n of .x,', 'li:nth-child(n of ,.x)', 'li:nth-child(n of .x,,.y)', 'li:nth-child(n of :is(.x))', 'li:nth-child(n of > .x)', 'li:nth-child(n of !)', 'li:nth-child(n of .x !)', 'li:nth-child(n of :scope)', 'li:nth-child(n of .x )', 'li:nth-child(n of.x)', 'li:nth-child(n of .x  ', 'li:nth-child(2n of [class])', 'li:nth-child(odd of :not(.x))', 'li:nth-last-child(even of *)', ':nth-child(1 of .x)'] as $s) {
  t($d, $s);
}

--EXPECT--
li:nth-child(2n+1 foo): 1,3,5
li:nth-child(2n-1.5.5): 1,3,5
li:nth-child(2n-1 .5): 1,3,5
li:nth-child(2n-1.5em): 1,3,5
li:nth-child(n-1.5x): 1,2,3,4,5,6
li:nth-child(2n-1%): 1,3,5
li:nth-child(2 .5): 2
li:nth-child(2.): 2
li:nth-child(n-1.5): 1,2,3,4,5,6
li:nth-child(2n-1.5): 1,3,5
li:nth-child(-n-1.5): 
li:nth-child(n-01.5): 1,2,3,4,5,6
li:nth-child(N-1.5): 1,2,3,4,5,6
li:nth-child(2N-1.5): 1,3,5
li:nth-child(2n-1.5 of li): 1,3,5
li:nth-child(2n+1 2): 1,3,5
li:nth-child(2n-1 x): 1,3,5
li:nth-child(2 (x) y): 2
li:nth-child(2 [ ) ] ): 2
li:nth-child(2 "a)" ): 2
li:nth-child(2 x): 2
li:nth-child(2n+1 (): 1,3,5
li:nth-child(n off .x): 1,2,3,4,5,6
li:nth-child(n of(.x)): 1,2,3,4,5,6
li:nth-child(2n+1.5): Invalid selector (Selectors. Unexpected token: 1.5)
li:nth-child(n-1x): Invalid selector (Selectors. Unexpected token: n-1x)
li:nth-child(n-1-): Invalid selector (Selectors. Unexpected token: n-1-)
li:nth-of-type(2n of .x): 2,4,6
li:nth-of-type(2n foo): 2,4,6
li:nth-last-of-type(1 x): 6
li:nth-child(: Invalid selector (Selectors. End Of File in pseudo function)
li:nth-child( : Invalid selector (Selectors. End Of File in pseudo function)
li:nth-child(2n+: Invalid selector (Selectors. End Of File in pseudo function)
li:nth-last-child(n-: Invalid selector (Selectors. End Of File in pseudo function)
li:nth-of-type(: Invalid selector (Selectors. End Of File in pseudo function)
li:nth-child(2n+1 of .x): 1,4
li:nth-child(odd of .x): 1,4
li:nth-child(1 OF .x): 1
li:nth-last-child(1 of .x): 6
li:nth-child(n of): Invalid selector (Selectors. End Of File in pseudo function)
li:nth-child(n of ): Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
li:nth-last-child(n of ): Invalid selector (Selectors. Pseudo function can't be empty: nth-last-child())
li:nth-child(2n+1 of): Invalid selector (Selectors. End Of File in pseudo function)
li:nth-child(2 of .x junk): 
li:nth-child(2n+1 of .x: 1,4
li:nth-child(2 of .x, ): Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
li:nth-child(2 of .x,): Invalid selector (Selectors. Pseudo function can't be empty: nth-child())
li:nth-child(-n+3 of .x): 1,3,4
li:nth-child(n of: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
li:nth-child(n of : Invalid selector (Selectors. Unexpected token: END-OF-FILE)
li:nth-child(n of .x,: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
li:nth-child(n of ,.x): Invalid selector (Selectors. Unexpected token: ,)
li:nth-child(n of .x,,.y): Invalid selector (Selectors. Unexpected token: ,)
li:nth-child(n of :is(.x)): 1,3,4,6
li:nth-child(n of > .x): Invalid selector (Selectors. Unexpected token: >)
li:nth-child(n of !): Invalid selector (Selectors. Unexpected token: !)
li:nth-child(n of .x !): Invalid selector (Selectors. Unexpected token: !)
li:nth-child(n of :scope): Invalid selector (Selectors. Not supported: scope)
li:nth-child(n of .x ): 1,3,4,6
li:nth-child(n of.x): 1,3,4,6
li:nth-child(n of .x  : 1,3,4,6
li:nth-child(2n of [class]): 3,6
li:nth-child(odd of :not(.x)): 2
li:nth-last-child(even of *): 1,3,5
:nth-child(1 of .x): 1
