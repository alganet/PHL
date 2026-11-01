--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Every element of a released array is destructed and their exceptions chain
--FILE--
<?php
class T { function __construct(public $n, public $throw = true) {} function __destruct() { echo "dtor {$this->n}\n"; if ($this->throw) throw new Exception("E{$this->n}"); } }
class Quiet { function __destruct() { try { throw new Exception("inner"); } catch (Exception $e) { echo "self-caught\n"; } } }
function chain($e) { $s = []; for ($x = $e; $x; $x = $x->getPrevious()) $s[] = $x->getMessage(); return implode(",", $s); }
function local() { $a = [new T(1), new T(2)]; echo "local end\n"; }
try { local(); } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
try { $n = [[new T(3)], [new T(4), new T(5)]]; $n = null; } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
try { $q = [new Quiet, new T(6), new Quiet]; $q = 0; } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
try { $one = [new T(7)]; unset($one); } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
try { $mix = [new T(8, false), new T(9)]; $mix = []; } catch (Exception $e) { echo "caught ", chain($e), "\n"; }
echo "end\n";
--EXPECT--
local end
dtor 1
dtor 2
caught E2,E1
dtor 3
dtor 4
dtor 5
caught E5,E4,E3
self-caught
dtor 6
self-caught
caught E6
dtor 7
caught E7
dtor 8
dtor 9
caught E9
end
