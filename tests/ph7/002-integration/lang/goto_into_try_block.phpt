--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto may land inside a try block, whose handlers and finally then apply
--DESCRIPTION--
php's only refusals of a goto INTO a block are a loop or switch and a finally
body; a try's handlers cover its instructions however they were reached, so a
goto into a try body (nested ones included, forward or backward, in a
function or a loop) lands there with the try's catch and finally live. Here
every such goto was a compile-time fatal, failing the whole file.
--FILE--
<?php
goto a;
try { echo 1; a: echo "2 "; throw new Exception("x"); } catch (Exception $e) { echo "caught\n"; }
function f($n) { if ($n) goto in; echo "skip "; try { echo "start "; in: echo "in "; if ($n == 2) throw new Exception("boom"); } catch (Exception $e) { echo "caught:", $e->getMessage(), " "; } finally { echo "fin "; } echo "end\n"; }
f(0); f(1); f(2);
foreach ([1, 2] as $i) { if ($i == 2) goto L2; try { echo "t$i "; L2: echo "l$i "; } catch (Exception $e) {} } echo "\n";
$c = 0; try { echo "body "; back: echo "back "; } finally { echo "F "; } if ($c++ < 1) goto back; echo "\n";
goto deep;
try { try { try { echo "x"; deep: echo "deep "; throw new RuntimeException("r"); } finally { echo "f3 "; } } catch (LogicException $e) { echo "no "; } } catch (RuntimeException $e) { echo "outer-caught\n"; }
?>
--EXPECT--
2 caught
skip start in fin end
in fin end
in caught:boom fin end
t1 l1 l2 
body back F back F 
deep f3 outer-caught