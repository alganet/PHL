--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`instanceof` takes a class name, a variable or a parenthesized expression
--FILE--
<?php
foreach ([
    '$a instanceof 1;',
    '$a instanceof "A";',
    '$a instanceof [1];',
    '$a instanceof f();',
    '$a instanceof new A;',
    '$a instanceof A::B;',
    '$a instanceof list;',
    'namespace N { class K {} var_dump(new K instanceof namespace\\K); }',
    '$c = "Countable"; $o = new stdClass; $o->c = "stdClass"; var_dump(new ArrayObject instanceof $c, $o instanceof $o->c, $o instanceof ("std" . "Class"), $o instanceof \stdClass);',
    'class P { public static $c = "P"; function t() { return $this instanceof static && $this instanceof self && $this instanceof P::$c; } } var_dump((new P)->t());',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a instanceof 1;": syntax error, unexpected integer "1" @1
"$a instanceof \"A\";": syntax error, unexpected double-quoted string "A" @1
"$a instanceof [1];": syntax error, unexpected token "[" @1
"$a instanceof f();": syntax error, unexpected token "(" @1
"$a instanceof new A;": syntax error, unexpected token "new" @1
"$a instanceof A::B;": syntax error, unexpected identifier "B", expecting variable or "$" @1
"$a instanceof list;": syntax error, unexpected token "list" @1
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
