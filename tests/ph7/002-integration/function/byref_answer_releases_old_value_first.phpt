--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A builtin's by-reference answer releases the old value first, which reads the variable as null
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
// a builtin's by-reference answer replaces the old value the way php's
// ZEND_TRY_ASSIGN_REF does: the old value is released first, and its
// destructor reads the variable as null
class Old {
    function __construct(public string $name) {}
    function __destruct() {
        global $pct, $count;
        echo $this->name, " destroyed; pct=", var_export($pct, true),
            " count=", var_export($count, true), "\n";
    }
}

$pct = new Old("pct");
var_dump(similar_text("abc", "abd", $pct));
var_dump($pct);

$count = [new Old("count")];
var_dump(str_replace("a", "b", "aa", $count));
var_dump($count);

class Thrower { function __destruct() { throw new Exception("in destructor"); } }
$p = new Thrower;
try {
    similar_text("a", "a", $p);
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
    foreach ($e->getTrace() as $f) {
        echo $f['function'], "(", implode(", ", array_map(fn($a) => var_export($a, true), $f['args'] ?? [])), ")\n";
    }
}
var_dump($p);
--EXPECT--
pct destroyed; pct=NULL count=NULL
int(2)
float(66.66666666666667)
count destroyed; pct=66.66666666666667 count=NULL
string(2) "bb"
int(2)
in destructor
__destruct()
similar_text('a', 'a', NULL)
float(100)
