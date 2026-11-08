--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
NoRewindIterator::rewind() does nothing, not even refuse an instance whose constructor never ran
--FILE--
<?php
function t($f) { try { var_dump($f()); } catch (\Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
$it = (new ReflectionClass(NoRewindIterator::class))->newInstanceWithoutConstructor();
t(fn() => $it->rewind());
t(fn() => $it->valid());
t(fn() => $it->current());
t(fn() => $it->next());
t(function () use ($it) { foreach ($it as $v) {} return 'done'; });
$ok = new NoRewindIterator(new ArrayIterator([1, 2]));
t(fn() => $ok->rewind());
t(fn() => $ok->current());
--EXPECT--
NULL
Error: The object is in an invalid state as the parent constructor was not called
Error: The object is in an invalid state as the parent constructor was not called
Error: The object is in an invalid state as the parent constructor was not called
Error: The object is in an invalid state as the parent constructor was not called
NULL
int(1)
