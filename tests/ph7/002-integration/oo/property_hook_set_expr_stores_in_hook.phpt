--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set => expr hook stores inside the hook, on the hook's line
--FILE--
<?php
// `set => expr` is php's shorthand for `set { $this->NAME = expr; }`: the
// store runs INSIDE the hook, on the hook's own line, however many lines
// the expression spans.
class C {
    public int $p {
        set => $value . "x";
    }
    public int $q {
        set
            =>
            $value
            . "x";
    }
    // `and` binds looser than `=`; the whole expression is still the value
    public $r { set => $value and false; }
}
function show(Throwable $e) {
    $f = $e->getTrace()[0];
    echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    echo "  frame: ", $f['class'], $f['type'], $f['function'], " called @", $f['line'], "\n";
}
$c = new C;
try { $c->p = 5; } catch (TypeError $e) { show($e); }
try { $c->q = 5; } catch (TypeError $e) { show($e); }
try { $c->p ??= 5; } catch (TypeError $e) { show($e); }
$c->r = true;
var_dump($c->r);

// Reached through parent::$x::set(), the parent's shorthand stores too.
class P { public int $s { set => $value * 2; } }
class K extends P { public int $s { set { parent::$s::set($value + 1); } } }
$k = new K;
$k->s = 3;
var_dump($k->s);
--EXPECT--
TypeError: Cannot assign string to property C::$p of type int @7
  frame: C->$p::set called @24
TypeError: Cannot assign string to property C::$q of type int @10
  frame: C->$q::set called @25
TypeError: Cannot assign string to property C::$p of type int @7
  frame: C->$p::set called @26
bool(false)
int(8)
