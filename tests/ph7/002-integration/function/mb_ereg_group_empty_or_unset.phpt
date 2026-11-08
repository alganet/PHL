--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty or unset mbregex group reads as php reads it in each function
--FILE--
<?php
function show($a) { echo json_encode($a), "\n"; }
// numbered: empty match, non-participating group, non-empty
mb_ereg('a(x*)(y)?(b)', 'ab', $m); show($m);
mb_ereg('(?<e>x*)(?<f>a)(?<g>q)?', 'a', $m); show($m);
mb_ereg_search_init('ab', 'a(x*)(y)?(b)'); show(mb_ereg_search_regs()); show(mb_ereg_search_getregs());
mb_ereg_search_init('ab', '(?<e>x*)(?<f>a)(?<g>q)?'); show(mb_ereg_search_regs()); show(mb_ereg_search_getregs());
echo mb_ereg_replace_callback('a(x*)(y)?(b)', function ($m) { show($m); return '!'; }, 'ab'), "\n";
echo mb_ereg_replace_callback('(?<e>x*)(?<f>a)(?<g>q)?', function ($m) { show($m); return '!'; }, 'a'), "\n";
--EXPECT--
["ab",false,false,"b"]
{"0":"a","1":false,"2":"a","3":false,"e":false,"f":"a","g":false}
["ab","",false,"b"]
["ab","",false,"b"]
{"0":"a","1":"","2":"a","3":false,"e":false,"f":"a","g":false}
{"0":"a","1":"","2":"a","3":false,"e":false,"f":"a","g":false}
["ab","","","b"]
!
{"0":"a","1":"","2":"a","3":"","e":false,"f":"a","g":false}
!
