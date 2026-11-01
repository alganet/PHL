--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Every local of a finished call is destructed and their exceptions chain
--FILE--
<?php
class T {
    function __construct(public $n, public $throw = true) {}
    function __destruct() {
        echo "dtor {$this->n}\n";
        if ($this->throw) throw new Exception("E{$this->n}");
    }
}
function chain($e) {
    $s = [];
    for ($x = $e; $x; $x = $x->getPrevious()) $s[] = $x->getMessage();
    return implode(",", $s);
}
function locals() { $a = new T(1); $b = new T(2); $c = new T(3, false); echo "locals end\n"; }
class Holder { function run() { $x = new T(4); $y = new T(5); return "ran"; } }
try { locals(); } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
try { var_dump((new Holder)->run()); } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
$closure = function () { $p = new T(6); $q = new T(7); };
try { $closure(); } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
echo "end\n";
--EXPECT--
locals end
dtor 1
dtor 2
dtor 3
caught E2,E1
dtor 4
dtor 5
caught E5,E4
dtor 6
dtor 7
caught E7,E6
end
