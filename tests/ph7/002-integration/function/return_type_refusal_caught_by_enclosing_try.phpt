--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return value its declared type refuses throws inside the try around the return
--FILE--
<?php
/* php verifies the return type AT the return statement, inside whatever try
 * encloses it: that try's catch takes the TypeError, and what it returns is
 * the answer. A catch that does not match lets it out after the finally. */
function a(): int { try { return "x"; } catch (TypeError $e) { echo get_class($e), "\n"; return 1; } }
var_dump(a());
function a2(): int { try { return "7"; } catch (TypeError $e) { return 1; } }
var_dump(a2());
function b(): int { try { return "x"; } finally { echo "b fin\n"; } }
try { b(); } catch (TypeError $e) { echo "b out: ", $e->getMessage(), "\n"; }
function b2(): int { try { return "x"; } catch (TypeError $e) { echo "b2 caught\n"; return 5; } finally { echo "b2 fin\n"; } }
var_dump(b2());
function d(): int { try { return "x"; } catch (Exception $e) { return 9; } }
try { d(); } catch (TypeError $e) { echo "d out\n"; }
function e(): int { try { throw new Exception; } catch (Exception $e) { return "y"; } }
try { e(); } catch (TypeError $x) { echo "e out\n"; }
function f(): ?string { try { try { return []; } finally { echo "f in\n"; } } catch (TypeError $e) { return "caught"; } }
var_dump(f());
class C { function m(): int { try { return new stdClass; } catch (TypeError $e) { return -1; } } }
var_dump((new C)->m());
function g(): int { foreach ([1,2] as $i) { try { return "z$i"; } catch (TypeError $e) { echo "g$i "; continue; } } return 0; }
var_dump(g());
function h(): void { try { return; } catch (TypeError $e) { echo "never\n"; } }
var_dump(h());
function k(int $n): int { if ($n > 3) return $n; try { return k($n + 1) . "x"; } catch (TypeError $e) { return -$n; } }
var_dump(k(0));
$cl = function(): int { try { return "q"; } catch (TypeError $e) { return 11; } };
var_dump($cl());
function strict_r(): string { try { return 5; } catch (TypeError $e) { return "c"; } }
var_dump(strict_r());
--EXPECT--
TypeError
int(1)
int(7)
b fin
b out: b(): Return value must be of type int, string returned
b2 caught
b2 fin
int(5)
d out
e out
f in
string(6) "caught"
int(-1)
g1 g2 int(0)
NULL
int(0)
int(11)
string(1) "5"
