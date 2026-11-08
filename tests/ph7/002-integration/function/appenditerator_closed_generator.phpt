--TEST--
AppendIterator refuses a generator that already ran to its end as a closed one, not as a rewind
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
function g() { yield 1; yield 2; }
$a = g(); foreach ($a as $v) {}
try { $a->rewind(); echo "ok\n"; } catch (Exception $e) { echo $e->getMessage(), "\n"; }
$b = g(); $b->current(); $b->next();
try { $b->rewind(); echo "ok\n"; } catch (Exception $e) { echo $e->getMessage(), "\n"; }
$c = g(); $c->current();
try { $c->rewind(); echo "ok\n"; } catch (Exception $e) { echo $e->getMessage(), "\n"; }
try { foreach ($a as $v) {} } catch (Exception $e) { echo $e->getMessage(), "\n"; }
$d = g(); foreach ($d as $v) { break; } $d->next(); $d->next();
try { iterator_to_array($d); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
$it = new AppendIterator(); $it->append(g()); iterator_to_array($it);
try { iterator_to_array($it); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
$done = g(); foreach ($done as $v) {}
$it2 = new AppendIterator();
try { $it2->append($done); echo "appended\n"; } catch (Exception $e) { echo "append: ", $e->getMessage(), "\n"; }
$it3 = new AppendIterator(); $it3->append(new ArrayIterator([1]));
try { $it3->append($done); echo "appended second\n"; } catch (Exception $e) { echo "append2: ", $e->getMessage(), "\n"; }
try { foreach ($it3 as $v) echo $v, "\n"; } catch (Exception $e) { echo "walk: ", $e->getMessage(), "\n"; }
--EXPECT--
Cannot rewind a generator that was already run
Cannot rewind a generator that was already run
ok
Cannot traverse an already closed generator
Cannot traverse an already closed generator
Cannot traverse an already closed generator
append: Cannot traverse an already closed generator
appended second
1
walk: Cannot traverse an already closed generator
