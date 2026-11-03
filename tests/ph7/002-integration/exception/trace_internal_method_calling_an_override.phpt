--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method an internal method calls shows "[internal function]" and the internal method's own frame
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
/* FilterIterator::rewind() asking accept() and RecursiveIteratorIterator::next()
 * asking beginChildren() are internal functions calling user code: the trace
 * has `[internal function]` for the override and a frame for the method. A
 * foreach over a RecursiveIteratorIterator is php's own C iterator, so there
 * the hook is called from the loop's line; a FilterIterator's foreach goes
 * through its methods. */
function show(Throwable $e) {
    echo preg_replace('~^#(\d) .*[/\\\\]~m', '#$1 ', $e->getTraceAsString()), "\n--\n";
}
class Rii extends RecursiveIteratorIterator { function beginChildren(): void { throw new Exception; } }
class Filter extends FilterIterator { function accept(): bool { throw new Exception; } }
try { $r = new Rii(new RecursiveArrayIterator([[1]])); $r->rewind(); } catch (Exception $e) { show($e); }
try { $r = new Rii(new RecursiveArrayIterator([[1]])); foreach ($r as $v) {} } catch (Exception $e) { show($e); }
try { (new Filter(new ArrayIterator([1])))->rewind(); } catch (Exception $e) { show($e); }
try { foreach (new Filter(new ArrayIterator([1])) as $v) {} } catch (Exception $e) { show($e); }
--EXPECTF--
#0 [internal function]: Rii->beginChildren()
#1 %s(13): RecursiveIteratorIterator->rewind()
#2 {main}
--
#0 %s(14): Rii->beginChildren()
#1 {main}
--
#0 [internal function]: Filter->accept()
#1 %s(15): FilterIterator->rewind()
#2 {main}
--
#0 [internal function]: Filter->accept()
#1 %s(16): FilterIterator->rewind()
#2 {main}
--
