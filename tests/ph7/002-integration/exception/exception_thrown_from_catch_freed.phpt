--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An exception thrown out of a catch block is freed once its last holder goes, so wrapping and re-throwing in a loop does not grow memory and its destructor runs at unset()
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 100; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 1000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'thrown from a catch: ', flat(function () { try { try { throw new Exception('a'); } catch (Exception $e) { throw new RuntimeException('b'); } } catch (Exception $e) {} }), "\n";
echo 'wrapped as previous: ', flat(function () { try { try { throw new Exception('a'); } catch (Exception $e) { throw new RuntimeException('b', 0, $e); } } catch (Exception $e) {} }), "\n";
echo 'rethrown as is: ', flat(function () { try { try { throw new Exception('a'); } catch (Exception $e) { throw $e; } } catch (Exception $e) {} }), "\n";
echo 'out of a function: ', flat(function () { $f = function () { try { throw new Exception('a'); } catch (Exception $e) { throw new LogicException('b'); } }; try { $f(); } catch (Exception $e) {} }), "\n";
/* the exception thrown out of the catch is freed when its last holder goes */
class Gone extends Exception { function __destruct() { echo "destructed\n"; } }
function t() {
    try {
        try { throw new Exception('first'); }
        catch (Exception $e) { throw new Gone('second', 0, $e); }
    } catch (Gone $g) { echo get_class($g->getPrevious()), ' ', $g->getMessage(), "\n"; }
    unset($g);
    echo "after unset\n";
}
t();
echo "done\n";
--EXPECT--
thrown from a catch: flat
wrapped as previous: flat
rethrown as is: flat
out of a function: flat
Exception second
destructed
after unset
done
