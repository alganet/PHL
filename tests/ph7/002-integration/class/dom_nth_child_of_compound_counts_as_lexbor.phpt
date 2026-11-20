--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
:nth-child() and :nth-last-child() count an "of" compound or list the way lexbor's walk does
--FILE--
<?php
$h = Dom\HTMLDocument::createFromString('<ul><li class="x" id="1"></li><li id="2"></li><li class="x" id="3"></li><li class="x y" id="4"></li><p class="x" id="5"></p><li class="x" id="6"></li><li class="y" id="7"></li></ul>', LIBXML_NOERROR);
$sels = ['li:nth-child(2n+1 of .x)', 'li:nth-last-child(2n+1 of .x)', ':nth-child(2n+1 of li.x)', ':nth-last-child(2n+1 of li.x)',
 ':nth-child(odd of .x, .y)', ':nth-last-child(odd of .x, .y)', ':nth-child(1 of li.x.y)', ':nth-last-child(1 of li.x.y)',
 ':nth-child(2 of li.x)', ':nth-last-child(2 of li.x)', ':nth-child(n of .x)', ':nth-last-child(-n+2 of li.x)', ':nth-child(2 of li, p)', ':nth-last-child(2 of li, p)',
 ':nth-last-child(1 of .x)', ':nth-last-child(1 of li)', ':nth-last-child(1 of li.y)', ':nth-last-child(1 of [id])', ':nth-last-child(2 of li[class])', ':nth-last-child(1 of :not(p))'];
foreach ($sels as $s) { $ids = []; foreach ($h->querySelectorAll($s) as $n) $ids[] = $n->id; echo str_pad($s, 36), implode(',', $ids), "\n"; }
--EXPECT--
li:nth-child(2n+1 of .x)            1,4,6
li:nth-last-child(2n+1 of .x)       1,4,6
:nth-child(2n+1 of li.x)            1,4,6
:nth-last-child(2n+1 of li.x)       1,4,6
:nth-child(odd of .x, .y)           1,3,5
:nth-last-child(odd of .x, .y)      1,3,5,7
:nth-child(1 of li.x.y)             4
:nth-last-child(1 of li.x.y)        
:nth-child(2 of li.x)               3
:nth-last-child(2 of li.x)          
:nth-child(n of .x)                 1,3,4,5,6
:nth-last-child(-n+2 of li.x)       6
:nth-child(2 of li, p)              2,6
:nth-last-child(2 of li, p)         4,6
:nth-last-child(1 of .x)            6
:nth-last-child(1 of li)            7
:nth-last-child(1 of li.y)          7
:nth-last-child(1 of [id])          7
:nth-last-child(2 of li[class])     6
:nth-last-child(1 of :not(p))       ,,,7
