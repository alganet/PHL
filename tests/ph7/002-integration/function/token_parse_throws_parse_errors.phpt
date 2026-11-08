--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
TOKEN_PARSE throws what the parser throws, declares nothing and autoloads nothing
--FILE--
<?php
function t($c) {
    try { $r = token_get_all($c, TOKEN_PARSE); echo "ok ", count($r), "\n"; }
    catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), ' @', var_export($e->getFile(), true), ':', $e->getLine(), "\n"; }
}
t('<?php invalid code;');
t("<?php\n\n\$a = ;");
t('<?php var_dump(078);');
t('<?php class A { public public $x; }');
t('<?php abstract final class B {}');
t('<?php static function h() {}');
// compile-stage refusals are not the parser's
t('<?php function f(){} function f(){}');
t('<?php break;');
t('<?php echo $a[];');
t('<?php namespace A; namespace B {}');
t('<?php class C extends Missing {} new C;');
t('<?php if (1): ?>x<?php endif;');
// nothing it compiled stays declared, and the running program's names are untouched
function existing() { return 'orig'; }
t('<?php function existing() { return "new"; } function fresh() {} class Fresh {}');
var_dump(existing(), function_exists('f'), function_exists('fresh'), class_exists('Fresh', false));
spl_autoload_register(function ($c) { echo "autoload $c\n"; });
t('<?php class Z extends NeverLoaded implements Iface { use Tr; }');
try { PhpToken::tokenize('<?php class { }', TOKEN_PARSE); }
catch (ParseError $e) { echo $e->getMessage(), ' ', $e->getLine(), "\n"; }
echo PhpToken::tokenize('<?php $a->class;', TOKEN_PARSE)[3]->getTokenName(), "\n";
--EXPECT--
ParseError: syntax error, unexpected identifier "code" @'':1
ParseError: syntax error, unexpected token ";" @'':3
ParseError: Invalid numeric literal @'':1
CompileError: Multiple access type modifiers are not allowed @'':1
CompileError: Cannot use the final modifier on an abstract class @'':1
ParseError: syntax error, unexpected identifier "h", expecting "(" @'':1
ok 16
ok 3
ok 7
ok 12
ok 16
ok 13
ok 31
string(4) "orig"
bool(false)
bool(false)
bool(false)
ok 21
syntax error, unexpected token "{", expecting identifier 1
T_STRING
