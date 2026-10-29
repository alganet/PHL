--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token php refuses before two adjacent operands is named first: a by-ref source or a postfix step that takes no variable
--FILE--
<?php
foreach ([
    '$s = & 1 $o;',
    '$s =& 1.5 $o;',
    '$s = & -1 $o;',
    '$s = & "a" $o;',
    '$s = & A $o;',
    '$s = & $a $o;',
    'f($s = & 1 $o);',
    'a ++ $i;',
    '$x = A::B ++ $i;',
    'f(a ++ $i);',
    '$x = [1] -- $i;',
    '$x = $o->p ++ $i;',
    '$x = A::$b ++ $i;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s = & 1 $o;": syntax error, unexpected integer "1" @1
"$s =& 1.5 $o;": syntax error, unexpected floating-point number "1.5" @1
"$s = & -1 $o;": syntax error, unexpected token "-" @1
"$s = & \"a\" $o;": syntax error, unexpected variable "$o", expecting "->" or "?->" or "[" @1
"$s = & A $o;": syntax error, unexpected variable "$o", expecting "->" or "?->" or "[" @1
"$s = & $a $o;": syntax error, unexpected variable "$o" @1
"f($s = & 1 $o);": syntax error, unexpected integer "1" @1
"a ++ $i;": syntax error, unexpected token "++" @1
"$x = A::B ++ $i;": syntax error, unexpected token "++" @1
"f(a ++ $i);": syntax error, unexpected token "++", expecting ")" @1
"$x = [1] -- $i;": syntax error, unexpected token "--" @1
"$x = $o->p ++ $i;": syntax error, unexpected variable "$i" @1
"$x = A::$b ++ $i;": syntax error, unexpected variable "$i" @1
