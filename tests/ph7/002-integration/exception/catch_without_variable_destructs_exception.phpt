--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch without a variable releases the exception before its body
--FILE--
<?php
class E extends Exception {
    function __destruct() { echo "destruct ", $this->getMessage(), "\n"; }
}
class Throwing extends Exception {
    function __destruct() { throw new RuntimeException("from destructor"); }
}

try { throw new E("plain"); } catch (E) { echo "catch body\n"; }

function f() { throw new E("deep"); }
try { f(); } catch (E) { echo "catch body\n"; }

try { throw new E("finally"); } catch (E) { echo "catch body\n"; } finally { echo "finally\n"; }

$held = new E("held");
try { throw $held; } catch (E) { echo "catch body, still held\n"; }
unset($held);

try {
    try {
        throw new Throwing("t");
    } catch (Throwing) {
        echo "not reached\n";
    }
} catch (RuntimeException $r) {
    echo "outer: ", $r->getMessage(), ", line ", $r->getLine(), "\n";
}
echo "done\n";
?>
--EXPECT--
destruct plain
catch body
destruct deep
catch body
destruct finally
catch body
finally
catch body, still held
destruct held
outer: from destructor, line 6
done
