--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A caught exception is held by its catch variable alone
--DESCRIPTION--
php's throw consumes its operand and the catch moves the exception into its
variable, so a catch body that rebinds or unsets the variable -- or throws a
new exception an outer catch binds to the same name -- lets the caught one go
there and then: its destructor runs before the code after it. The throw's own
reference was kept here until the throw's site finished, after the whole
handler had run, so those destructors ran late.
--FILE--
<?php
class E1 extends Exception { function __destruct() { echo "destruct ", $this->getMessage(), "\n"; } }

/* replaced: the outer catch's binding lets the first exception go */
function replaced() {
    try {
        try { throw new E1("one"); }
        catch (E1 $e) { echo "caught one\n"; throw new E1("two"); }
    } catch (E1 $e) { echo "caught ", $e->getMessage(), "\n"; }
    echo "after\n";
}
replaced();
echo "==\n";
try { throw new E1("nulled"); } catch (E1 $e) { $e = null; echo "after null\n"; }
try { throw new E1("unset"); } catch (Exception $x) { unset($x); echo "after unset\n"; }
try { throw new E1("fin"); } catch (E1 $e) { $e = null; echo "after null\n"; } finally { echo "finally\n"; }
echo "==\n";
/* from a callee, a re-throw, a local, a callback, a fiber */
function rethrows() { try { throw new E1("rethrown"); } catch (E1 $e) { throw $e; } }
try { rethrows(); } catch (E1 $e) { $e = null; echo "after rethrown\n"; }
function thrower() { $l = new E1("local"); throw $l; }
try { thrower(); } catch (E1 $e) { $e = null; echo "after local\n"; }
try { array_map(function ($x) { throw new E1("callback"); }, [1]); } catch (E1 $e) { $e = null; echo "after callback\n"; }
$f = new Fiber(function () { try { Fiber::suspend(); throw new E1("fiber"); } catch (E1 $e) { $e = null; echo "after fiber\n"; } });
$f->start(); $f->resume();
echo "==\n";
/* still held elsewhere, it stays */
$keep = null;
try { throw new E1("kept"); } catch (E1 $e) { $keep = $e; $e = null; echo "still kept\n"; }
$keep = null;
try { try { throw new E1("p1"); } catch (E1 $e) { throw new E1("p2", 0, $e); } }
catch (E1 $e) { echo "previous ", $e->getPrevious()->getMessage(), "\n"; $e = null; echo "chain gone\n"; }
try { throw new E1("no variable"); } catch (E1) { echo "caught without a variable\n"; }
function gen() { try { yield 1; throw new E1("generator"); } catch (E1 $e) { $e = null; echo "after generator\n"; yield 2; } }
foreach (gen() as $v) { echo "v$v\n"; }
echo "end\n";
--EXPECT--
caught one
destruct one
caught two
after
destruct two
==
destruct nulled
after null
destruct unset
after unset
destruct fin
after null
finally
==
destruct rethrown
after rethrown
destruct local
after local
destruct callback
after callback
destruct fiber
after fiber
==
still kept
destruct kept
previous p1
destruct p2
destruct p1
chain gone
destruct no variable
caught without a variable
v1
destruct generator
after generator
v2
end
