--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
End of input names a bracket an earlier <?php block left open
--DESCRIPTION--
php's scanner keeps one bracket stack for the whole file, so a `{` opened
before a `?>` is still the one it reports unclosed at the end of the input.
--FILE--
<?php
foreach ([
    'if (1) { echo 1; ?>x<?php echo 2,',
    "if (1) {\n echo 1; ?>x<?php echo 2,\n\n",
    'function f() { if (1) { ?>a<?php } ?>b<?php echo (',
    'if (1) { ?>x<?php } echo 2,',
    'while (1) { ?>x<?php if (2) { ?>y<?php $a = [1,',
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
"if (1) { echo 1; ?>x<?php echo 2,": Unclosed '{' @1
"if (1) {\n echo 1; ?>x<?php echo 2,\n\n": Unclosed '{' on line 1 @4
"function f() { if (1) { ?>a<?php } ?>b<?php echo (": Unclosed '(' @1
"if (1) { ?>x<?php } echo 2,": syntax error, unexpected end of file @1
"while (1) { ?>x<?php if (2) { ?>y<?php $a = [1,": Unclosed '[' @1
