--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression that throws reports the line of the node that threw
--FILE--
<?php
class Arr {
    public static $s = [
        'k' => UNDEF_A,
    ];
}
class Sum {
    const A = 1 +
        UNDEF_B;
}
class Ref {
    const A = self::MISSING;
}
class Lone {
    public static $s = UNDEF_C;
}
class Typed {
    public int $p = self::MISSING;
}

$probes = [
    'static array element' => fn() => Arr::$s,
    'constant operand'     => fn() => Sum::A,
    'class constant'       => fn() => Ref::A,
    'lone constant'        => fn() => Lone::$s,
    'typed default'        => fn() => new Typed,
];
foreach ($probes as $what => $probe) {
    try {
        $probe();
    } catch (Error $e) {
        echo $what, ': ', $e->getMessage(), ' on line ', $e->getLine(), "\n";
    }
}
?>
--EXPECT--
static array element: Undefined constant "UNDEF_A" on line 4
constant operand: Undefined constant "UNDEF_B" on line 9
class constant: Undefined constant self::MISSING on line 12
lone constant: Undefined constant "UNDEF_C" on line 25
typed default: Undefined constant self::MISSING on line 18
