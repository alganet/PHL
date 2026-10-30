--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator after a postfix step is named wanting what follows a whole expression; a step on a bare name or literal is named itself
--FILE--
<?php
foreach ([
    'echo $a ++ -> b ;',
    'echo $a -> b ?-> c ++ :: D ;',
    'f( $a ++ -> b );',
    '$x = [ $a ++ -> b ];',
    'echo A ++ :: $e ;',
    'echo 1 ++ -> b ;',
    '$a ++ -> b ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"echo $a ++ -> b ;": syntax error, unexpected token "->", expecting "," or ";"
"echo $a -> b ?-> c ++ :: D ;": syntax error, unexpected token "::", expecting "," or ";"
"f( $a ++ -> b );": syntax error, unexpected token "->", expecting ")"
"$x = [ $a ++ -> b ];": syntax error, unexpected token "->", expecting "]"
"echo A ++ :: $e ;": syntax error, unexpected token "++", expecting "," or ";"
"echo 1 ++ -> b ;": syntax error, unexpected token "++", expecting "," or ";"
"$a ++ -> b ;": syntax error, unexpected token "->"
