--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\TokenList::replace() onto a token already in the set removes the old one in place
--FILE--
<?php
foreach ([['A B C', 'A', 'C'], ['A B C', 'C', 'A'], ['A B C', 'B', 'B'], ['A B C', 'B', 'Z'], ['A B C', 'Q', 'A'], ['A  B   C B', 'C', 'B'], ['A B C D', 'D', 'B'], ['a', 'a', 'A']] as [$v, $o, $n]) {
  $d = Dom\XMLDocument::createFromString('<r class="' . $v . '"/>'); $l = $d->documentElement->classList;
  $r = $l->replace($o, $n);
  echo str_pad("'$v' $o->$n", 22), var_export($r, true), " '", $d->documentElement->getAttribute('class'), "' ", implode(',', iterator_to_array($l)), "\n";
}
--EXPECT--
'A B C' A->C          true 'B C' B,C
'A B C' C->A          true 'A B' A,B
'A B C' B->B          true 'A B C' A,B,C
'A B C' B->Z          true 'A Z C' A,Z,C
'A B C' Q->A          false 'A B C' A,B,C
'A  B   C B' C->B     true 'A B' A,B
'A B C D' D->B        true 'A B C' A,B,C
'a' a->A              true 'A' A
