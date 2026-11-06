--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
TOKEN_PARSE tags reserved words in a trait adaptation as identifiers
--FILE--
<?php
// Under TOKEN_PARSE a trait adaptation's method names and aliases are
// identifiers, reserved words included -- the word before `as`, and an alias
// that ends the rule. A visibility modifier right after `as` stays one, and a
// foreach's `as` is left alone.
$code = '<?php class C { use A, B { namespace as bar; list as protected; B::class insteadof A; '
    . 'A::list as public echo; foo as default; } } foreach (array(1) as $k) {}';
foreach (PhpToken::tokenize($code, TOKEN_PARSE) as $token) {
    if ($token->id !== T_WHITESPACE) {
        echo $token->getTokenName(), ' ', $token->text, "\n";
    }
}
--EXPECT--
T_OPEN_TAG <?php 
T_CLASS class
T_STRING C
{ {
T_USE use
T_STRING A
, ,
T_STRING B
{ {
T_STRING namespace
T_AS as
T_STRING bar
; ;
T_STRING list
T_AS as
T_PROTECTED protected
; ;
T_STRING B
T_DOUBLE_COLON ::
T_STRING class
T_INSTEADOF insteadof
T_STRING A
; ;
T_STRING A
T_DOUBLE_COLON ::
T_STRING list
T_AS as
T_PUBLIC public
T_STRING echo
; ;
T_STRING foo
T_AS as
T_STRING default
; ;
} }
} }
T_FOREACH foreach
( (
T_ARRAY array
( (
T_LNUMBER 1
) )
T_AS as
T_VARIABLE $k
) )
{ {
} }
