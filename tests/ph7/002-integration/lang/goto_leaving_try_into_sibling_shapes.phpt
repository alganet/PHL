--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto that leaves a try (or a catch body) for a label inside another try runs what it leaves and lands with the handler live
--FILE--
<?php
try { echo "a1\n"; goto A; } catch (Exception $e) { echo "never\n"; }
try { echo "never\n"; A: echo "a2\n"; throw new Exception('in2'); } catch (Exception $e) { echo "caught in try2: ", $e->getMessage(), "\n"; }
echo "==\n";
try { try { echo "b1\n"; goto B; } finally { echo "inner fin\n"; } } finally { echo "outer fin\n"; }
try { try { B: echo "b2\n"; } finally { echo "fin2a\n"; } } finally { echo "fin2b\n"; }
echo "==\n";
$n = 0;
C: try { echo "c$n\n"; $n++; if ($n < 3) goto D; } finally { echo "cf$n\n"; }
echo "past c\n";
goto E;
try { D: echo "d$n\n"; goto C; } finally { echo "df$n\n"; }
E: echo "==\n";
function f() { try { goto F; } finally { echo "f fin\n"; } try { F: echo "f2\n"; return 7; } finally { echo "f2 fin\n"; } }
var_dump(f());
try { throw new Exception('x'); } catch (Exception $e) { echo "c1\n"; goto H; } finally { echo "f1\n"; }
try { H: echo "landed\n"; throw new Exception('y'); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
function k() { try { throw new Exception('z'); } catch (Exception $e) { goto K; } try { K: echo "k landed\n"; } finally { echo "k fin\n"; } }
k();
--EXPECT--
a1
a2
caught in try2: in2
==
b1
inner fin
outer fin
b2
fin2a
fin2b
==
c0
cf1
d1
df1
c1
cf2
d2
df2
c2
cf3
past c
==
f fin
f2
f2 fin
int(7)
c1
f1
landed
caught y
k landed
k fin
