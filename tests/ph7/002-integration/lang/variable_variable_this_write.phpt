--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Writing through a variable-variable that names this is "Cannot re-assign $this"
--FILE--
<?php
function attempts() {
    $n = 'this';
    foreach ([
        'store'    => function () use ($n) { $$n = 1; },
        'concat'   => function () use ($n) { $$n .= 'x'; },
        'increment'=> function () use ($n) { $$n++; },
        'append'   => function () use ($n) { $$n[] = 1; },
        'list'     => function () use ($n) { [$$n] = [1]; },
        'foreach'  => function () use ($n) { foreach ([1] as $$n) {} },
    ] as $what => $f) {
        try {
            $f();
            echo "$what: allowed\n";
        } catch (Error $e) {
            echo "$what: ", $e->getMessage(), "\n";
        }
    }
}
attempts();
class C {
    function m() {
        $n = 'this';
        try { $$n = 1; } catch (Error $e) { echo "method: ", $e->getMessage(), "\n"; }
        var_dump($$n === $this);   // a read is the receiver
    }
}
(new C)->m();
$n = 'other';
$$n = 5;
echo $other, "\n";
?>
--EXPECT--
store: Cannot re-assign $this
concat: Cannot re-assign $this
increment: Cannot re-assign $this
append: Cannot re-assign $this
list: Cannot re-assign $this
foreach: Cannot re-assign $this
method: Cannot re-assign $this
bool(true)
5
