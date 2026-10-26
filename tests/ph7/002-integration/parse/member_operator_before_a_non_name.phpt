--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token after -> or ?-> that opens no member name is named before anything after it
--FILE--
<?php
foreach ([
    'echo $a ?-> 1 c;',
    'echo $a ?-> ( c ( ) , $d ) ;',
    'echo $a -> [1] [2];',
    'f($a ?-> "x" 1);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = new stdClass; $o->list = 1; $o->b = new stdClass; $o->b->c = 2; $n = "list";
echo $o->list, $o?->b?->c, $o->{"list"}, $o->$n, "\n";
--EXPECT--
"echo $a ?-> 1 c;": syntax error, unexpected integer "1", expecting identifier or variable or "{" or "$" @1
"echo $a ?-> ( c ( ) , $d ) ;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"echo $a -> [1] [2];": syntax error, unexpected token "[", expecting identifier or variable or "{" or "$" @1
"f($a ?-> \"x\" 1);": syntax error, unexpected double-quoted string "x", expecting identifier or variable or "{" or "$" @1
1211
