--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A syntax error anywhere in a unit is reported in place of an earlier compile fatal
--DESCRIPTION--
php parses a whole unit before compiling any of it, so a syntax error reports in
place of a compile fatal raised above it: a redeclared function or method, an
abstract method in a concrete class, a misplaced break, a repeated parameter. A
class name already taken is refused even later, where the declaration runs, so a
compile fatal below it wins as well. This engine reported the first refusal it met
and stopped.
--FILE--
<?php
/* php parses the whole unit before it compiles any of it, so a syntax error
 * anywhere in the unit is reported in place of a compile fatal raised earlier
 * in it. A class name already taken is refused later still, where the
 * declaration runs, so a compile fatal further down wins over that one too. */
$cases = [
    'function redeclared'  => "function f1(){}\nfunction f1(){}\n\$x = ;",
    'class redeclared'     => "class C1{}\nclass C1{}\n\$x = ;",
    'interface redeclared' => "interface I1{} interface I1{}\n\$x = ;",
    'trait redeclared'     => "trait T1{} trait T1{}\n\$x = ;",
    'enum redeclared'      => "enum E1{} enum E1{}\n\$x = ;",
    'internal class name'  => "class DateTime{}\n\$x = ;",
    'internal function'    => "function strlen(){}\n\$x = ;",
    'abstract in concrete' => "class C2{ abstract function f(); }\n\$x = ;",
    'break outside loop'   => "break;\n\$x = ;",
    'parameter twice'      => "function g2(\$a, \$a){}\n\$x = ;",
    'method redeclared'    => "class C3{ function f(){} function f(){} }\n\$x = ;",
];
foreach ($cases as $name => $code) {
    try {
        eval($code);
        echo "$name: compiled\n";
    } catch (ParseError $e) {
        echo "$name: ParseError: ", $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
}
var_dump(function_exists('f1'), class_exists('C1', false), interface_exists('I1', false));
echo "-- a compile fatal below a taken class name:\n";
eval("class C4{}\nclass C4{}\nfunction q(){ break; }");
echo "unreached\n";
?>
--EXPECTF--
function redeclared: ParseError: syntax error, unexpected token ";" (line 3)
class redeclared: ParseError: syntax error, unexpected token ";" (line 3)
interface redeclared: ParseError: syntax error, unexpected token ";" (line 2)
trait redeclared: ParseError: syntax error, unexpected token ";" (line 2)
enum redeclared: ParseError: syntax error, unexpected token ";" (line 2)
internal class name: ParseError: syntax error, unexpected token ";" (line 2)
internal function: ParseError: syntax error, unexpected token ";" (line 2)
abstract in concrete: ParseError: syntax error, unexpected token ";" (line 2)
break outside loop: ParseError: syntax error, unexpected token ";" (line 2)
parameter twice: ParseError: syntax error, unexpected token ";" (line 2)
method redeclared: ParseError: syntax error, unexpected token ";" (line 2)
bool(false)
bool(false)
bool(false)
-- a compile fatal below a taken class name:
