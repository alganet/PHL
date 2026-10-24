--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Empty parentheses where an operand belongs are php's parse error at the closing parenthesis
--FILE--
<?php
foreach ([
    '();', '( );', '(()) ;', '$x = ();', 'echo ();', 'return ();', 'if (()) {}', 'while (()) {}',
    'f(());', '$x = [()];', '$x = 1 + ();',
    '$x = (1) + (2); echo $x, "\n";',
    'if (0) { exit(); die(); exit( ); } echo "exit-ok\n";',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"();": syntax error, unexpected token ")" @1
"( );": syntax error, unexpected token ")" @1
"(()) ;": syntax error, unexpected token ")" @1
"$x = ();": syntax error, unexpected token ")" @1
"echo ();": syntax error, unexpected token ")" @1
"return ();": syntax error, unexpected token ")" @1
"if (()) {}": syntax error, unexpected token ")" @1
"while (()) {}": syntax error, unexpected token ")" @1
"f(());": syntax error, unexpected token ")" @1
"$x = [()];": syntax error, unexpected token ")" @1
"$x = 1 + ();": syntax error, unexpected token ")" @1
3
"$x = (1) + (2); echo $x, \"\\n\";": ran
exit-ok
"if (0) { exit(); die(); exit( ); } echo \"exit-ok\\n\";": ran
