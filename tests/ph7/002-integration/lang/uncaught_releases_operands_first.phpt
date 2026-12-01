--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught throw frees each frame's pending operands, then its locals, before the report
--DESCRIPTION--
php unwinds frame by frame before it reports an uncaught exception: each
frame's unfinished expression (`take(new D, f())`) is freed, then its locals,
innermost frame first, and the top level's operands too -- its variables stay
for the shutdown. Here the uncaught path dropped each frame's locals, but the
operands only went after the report.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "destruct {$this->n}\n"; } }
function take(...$a) {}
function thrower() { $local = new D("thrower local"); throw new Exception("uncaught"); }
function middle() { $local = new D("middle local"); return take(new D("middle operand"), thrower()); }
register_shutdown_function(function () { echo "shutdown\n"; });
$global = new D("global");
take(new D("main operand"), array_map(fn($x) => middle(), [1]));
--EXPECTF--
destruct thrower local
destruct middle operand
destruct middle local
destruct main operand
%s Fatal error:  Uncaught Exception: uncaught in %s
Stack trace:
%A
  thrown in %s on line %d
shutdown
destruct global
