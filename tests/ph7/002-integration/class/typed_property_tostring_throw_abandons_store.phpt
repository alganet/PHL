--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed property store whose __toString() coercion throws stores nothing
--FILE--
<?php
class Refuses {
    public function __toString(): string { throw new Exception('no string'); }
}
class Target {
    public string $text;
    public string $kept = 'kept';
    public string|int $either = 7;
    public ?string $maybe = null;
    public static string $shared = 'shared';
}

function attempt(string $label, Closure $store) {
    try {
        $store();
        echo $label, ": stored\n";
    } catch (Exception $e) {
        echo $label, ': ', $e->getMessage(), "\n";
    }
}

$t = new Target;
attempt('uninitialized', function () use ($t) { $t->text = new Refuses; });
attempt('initialized', function () use ($t) { $t->kept = new Refuses; });
attempt('union', function () use ($t) { $t->either = new Refuses; });
attempt('nullable', function () use ($t) { $t->maybe = new Refuses; });
attempt('static', function () { Target::$shared = new Refuses; });
attempt('compound', function () use ($t) { $t->kept .= new Refuses; });

var_dump(isset($t->text), $t->kept, $t->either, $t->maybe, Target::$shared);
?>
--EXPECT--
uninitialized: no string
initialized: no string
union: no string
nullable: no string
static: no string
compound: no string
bool(false)
string(4) "kept"
int(7)
NULL
string(6) "shared"
